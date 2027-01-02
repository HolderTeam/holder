#include "home/Home.h"

#include "api/Contract.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "text/Ascii.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <tuple>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;
using nlohmann::json;

// Whether anything is there, a link included.
bool present(const fs::path& path) {
  std::error_code ignored;
  const auto type = fs::symlink_status(path, ignored).type();
  return type != fs::file_type::not_found && type != fs::file_type::none;
}

std::optional<std::string> read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return std::nullopt;
  return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

bool encrypted(const Project& project) {
  return project.privacy_mode == "encrypted_git" && project.project_key_id &&
         !project.project_key_id->empty();
}

std::string encode(const Project& project, const json& body) {
  return holder::privacy::encrypt_project_blob(
      project.project_id,
      *project.project_key_id,
      body.dump(2) + '\n'
  );
}

std::optional<json> decode(const Project& project, const std::string& raw) {
  try {
    auto body = json::parse(
        holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, raw)
    );
    if (body.is_object()) return std::make_optional<json>(std::move(body));
  } catch (const std::exception&) {
  }
  return std::nullopt;
}

// The mark, if it's this project's own. One that this project's key doesn't open, or that names
// another project, was put there by somebody: it would only stop the project being shared.
bool marked(const Project& project) {
  const auto path = path_from_utf8(project.root_path) / kHomeMarkPath;
  std::error_code ignored;
  if (fs::symlink_status(path, ignored).type() != fs::file_type::regular) return false;
  if (!project.project_key_id || project.project_key_id->empty()) return false;
  try {
    static_cast<void>(
        holder::privacy::load_project_key_bytes(project.project_id, *project.project_key_id)
    );
  } catch (const std::exception&) {
    // It can't be checked without the key, so it may well be a Home.
    return encrypted(project);
  }
  const auto raw = read(path);
  const auto body = raw ? decode(project, *raw) : std::nullopt;
  return body && body->value("project_id", json()) == project.project_id;
}

// Whether this device's note, which never leaves it, names the project.
bool noted(const Project& project) {
  const auto note = path_from_utf8(project.root_path) / kThisDevicesHomePath;
  return present(note) && read(note) == project.project_id;
}

void write_mark(holder::git::GitOps& git, const Project& project) {
  auto operation = git.lock_operation(path_from_utf8(project.root_path));
  // Encrypted first: without the key, nothing is touched.
  const auto mark = encode(project, {{"version", 1}, {"project_id", project.project_id}});
  holder::core::require_no_link_below(path_from_utf8(project.root_path), kHomeMarkPath);
  git.open_for_writing(path_from_utf8(project.root_path));
  git.write_file(kHomeMarkPath, mark);
  git.stage_path(kHomeMarkPath);
  holder::privacy::assert_encryption_index_paths_safe(project.root_path, {kHomeMarkPath});
  git.commit("Update project metadata");
}

bool waits_for_first_pull(const Project& project) {
  return fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath);
}

bool is_called_home(const std::string& name) {
  const std::string_view home = holder::contract::HOME_PROJECT_NAME;
  return std::ranges::equal(name, home, [](unsigned char a, unsigned char b) {
    return holder::text::ascii::to_lower(a) == holder::text::ascii::to_lower(b);
  });
}

// Whether somebody else could have this project, as far as the device can tell.
bool may_be_shared(holder::platform::Db& db, const Project& project) {
  const fs::path root = path_from_utf8(project.root_path);
  if (project.git_remote_url && !project.git_remote_url->empty()) return true;
  if (holder::git::GitRepo::saved_remote_url(root, "origin")) return true;
  if (const auto sync = holder::project::ProjectSyncRepo(db).get(project.project_id);
      sync && (sync->last_pull_at || sync->last_push_at))
    return true;
  if (present(root / ".holder/devices")) return true;
  // Opened from a file someone made: they have its key too.
  holder::git::GitRepo repo;
  repo.open_or_init(root);
  constexpr std::size_t kEnough = 100000;
  const auto history = repo.history_all(kEnough, std::nullopt, kEnough);
  return history.has_more || history.scan_limited ||
         std::ranges::any_of(history.commits, [](const auto& commit) {
           return commit.message.starts_with("Restore encrypted project metadata");
         });
}

bool older(const Project& a, const Project& b) {
  return std::tie(a.created_at, a.project_id) < std::tie(b.created_at, b.project_id);
}

void check_name(const std::string& name) {
  const bool plain = std::ranges::all_of(name, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
  });
  if (name.empty() || name.size() > 64 || !plain)
    throw std::invalid_argument("not a name for a record in Home: " + name);
}

std::string record_path(const std::string& kind, const std::string& id) {
  check_name(kind);
  check_name(id);
  return std::string(kHomeDir) + "/" + kind + "/" + id + ".json";
}

void require_writable_home(const Project& home) {
  if (!is_home(home)) throw std::invalid_argument("this project isn't this device's Home");
  if (waits_for_first_pull(home)) throw std::runtime_error("Home hasn't pulled yet");
}

std::optional<json> read_record(const Project& home, const std::string& path) {
  if (!encrypted(home)) throw std::invalid_argument("Home has to be encrypted");
  holder::core::require_no_link_below(path_from_utf8(home.root_path), path);
  const auto file = path_from_utf8(home.root_path) / path;
  if (!fs::exists(file)) return std::nullopt;
  const auto raw = read(file);
  auto body = raw ? decode(home, *raw) : std::nullopt;
  if (!body)
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::EnvelopeInvalid,
        "Home record can't be read"
    );
  return body;
}

void write_record(
    holder::git::GitOps& git,
    const Project& home,
    const std::string& path,
    json body
) {
  if (!body.is_object()) throw std::invalid_argument("a record in Home is an object");
  auto operation = git.lock_operation(path_from_utf8(home.root_path));
  require_writable_home(home);
  if (!body.contains("version")) body["version"] = 1;
  holder::core::require_no_link_below(path_from_utf8(home.root_path), path);
  if (const auto raw = read(path_from_utf8(home.root_path) / path);
      raw && decode(home, *raw) == body) {
    // Stopped after writing it, Holder may not have saved it in Git.
    holder::git::GitRepo repo;
    repo.open_existing(path_from_utf8(home.root_path));
    if (repo.path_is_clean(path)) return;
  }
  const auto bytes = encode(home, body);
  git.open_for_writing(path_from_utf8(home.root_path));
  git.write_file(path, bytes);
  git.stage_path(path);
  holder::privacy::assert_encryption_index_paths_safe(home.root_path, {path});
  git.commit("Update Home");
}

} // namespace

bool is_home_path(const std::string& relative_path) {
  return relative_path.starts_with(std::string(kHomeDir) + "/");
}

bool is_home(const Project& project) { return encrypted(project) && noted(project); }

bool is_any_home(const Project& project) { return noted(project) || marked(project); }

bool is_marked_home(const Project& project) {
  if (!encrypted(project)) return false;
  const auto path = path_from_utf8(project.root_path) / kHomeMarkPath;
  std::error_code ignored;
  if (fs::symlink_status(path, ignored).type() != fs::file_type::regular) return false;
  const auto raw = read(path);
  const auto body = raw ? decode(project, *raw) : std::nullopt;
  return body && body->value("project_id", json()) == project.project_id;
}

void make_home(holder::git::GitOps& git, const Project& project) {
  if (!encrypted(project)) throw std::invalid_argument("Home has to be encrypted");
  if (!marked(project)) write_mark(git, project);
  // Written once, and whole or not at all: without it a Home that syncs is never Home here again.
  if (!noted(project))
    holder::core::RealFs().write_file(
        path_from_utf8(project.root_path) / kThisDevicesHomePath,
        project.project_id
    );
}

void settle_home(holder::platform::Db& db, holder::git::GitOps& git) {
  auto projects = holder::project::ProjectRepo(db).list();
  std::ranges::sort(projects, older);
  std::vector<Project> homes;
  std::ranges::copy_if(projects, std::back_inserter(homes), is_home);
  const auto attempt = [](const Project& project, const auto& body) {
    try {
      body();
      return true;
    } catch (const std::exception& error) {
      spdlog::warn("Can't settle Home in project {} yet: {}", project.project_id, error.what());
      return false;
    }
  };
  // Which is the older can't be told yet.
  if (homes.size() > 1 && std::ranges::any_of(homes, [](const Project& home) {
        return holder::project::is_unread(path_from_utf8(home.root_path));
      }))
    return;
  if (!homes.empty()) {
    // One that was removed from this device and came back, after another took its place.
    for (auto home = homes.begin() + 1; home != homes.end(); ++home) {
      std::error_code ignored;
      fs::remove(path_from_utf8(home->root_path) / kThisDevicesHomePath, ignored);
    }
    const auto& home = homes.front();
    if (!waits_for_first_pull(home))
      attempt(home, [&] {
        make_home(git, home);
      });
    return;
  }
  for (const auto& project : projects) {
    if (!encrypted(project) || !is_called_home(project.name) || waits_for_first_pull(project) ||
        holder::project::is_unread(path_from_utf8(project.root_path)))
      continue;
    bool made = false;
    attempt(project, [&] {
      auto operation = git.lock_operation(path_from_utf8(project.root_path));
      if (may_be_shared(db, project)) return;
      make_home(git, project);
      made = true;
    });
    if (made) return;
  }
}

HomeRecords list_home_records(const Project& home, const std::string& kind) {
  check_name(kind);
  if (!encrypted(home)) throw std::invalid_argument("Home has to be encrypted");
  HomeRecords out;
  const auto relative = std::string(kHomeDir) + "/" + kind;
  const auto folder = path_from_utf8(home.root_path) / relative;
  if (!present(folder)) return out;
  holder::core::require_no_link_below(path_from_utf8(home.root_path), relative);
  for (const auto& entry : fs::directory_iterator(folder)) {
    if (entry.is_symlink() || !entry.is_regular_file() || entry.path().extension() != ".json")
      continue;
    if (holder::privacy::left_by_the_system(path_to_utf8(entry.path().filename()))) continue;
    const auto id = path_to_utf8(entry.path().stem());
    const auto raw = read(entry.path());
    auto body = raw ? decode(home, *raw) : std::nullopt;
    if (body) {
      out.records.push_back({id, std::move(*body)});
    } else {
      out.unreadable.push_back(id);
    }
  }
  std::ranges::sort(out.records, {}, &HomeRecord::id);
  std::ranges::sort(out.unreadable);
  return out;
}

std::optional<json> get_home_record(
    const Project& home,
    const std::string& kind,
    const std::string& id
) {
  return read_record(home, record_path(kind, id));
}

void put_home_record(
    holder::git::GitOps& git,
    const Project& home,
    const std::string& kind,
    const std::string& id,
    json body
) {
  write_record(git, home, record_path(kind, id), std::move(body));
}

json home_mark(const Project& home) {
  auto mark = read_record(home, kHomeMarkPath);
  if (!mark || mark->value("project_id", json()) != home.project_id)
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::EnvelopeMetadataMismatch,
        "invalid Home mark"
    );
  return std::move(*mark);
}

void update_home_mark(holder::git::GitOps& git, const Project& home, json body) {
  if (body.value("project_id", json()) != home.project_id)
    throw std::invalid_argument("mark names another Home");
  write_record(git, home, kHomeMarkPath, std::move(body));
}

bool remove_home_record(
    holder::git::GitOps& git,
    const Project& home,
    const std::string& kind,
    const std::string& id
) {
  const auto path = record_path(kind, id);
  auto operation = git.lock_operation(path_from_utf8(home.root_path));
  require_writable_home(home);
  if (!present(path_from_utf8(home.root_path) / path)) return false;
  holder::core::require_no_link_below(path_from_utf8(home.root_path), path);
  git.open_for_writing(path_from_utf8(home.root_path));
  fs::remove(path_from_utf8(home.root_path) / path);
  git.remove_path(path);
  git.commit("Update Home");
  return true;
}

} // namespace holder::home
