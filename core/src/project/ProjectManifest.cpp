#include "project/ProjectManifest.h"

#include "git/GitRepo.h"
#include "home/Home.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ManifestBody.h"
#include "project/ProjectPaths.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace holder::project {
namespace {

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("failed to open project metadata: " + path_to_utf8(path));
  }
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string required_nonempty_string(
    const nlohmann::json& body,
    const char* field,
    const std::filesystem::path& path
) {
  if (!body.contains(field) || !body.at(field).is_string()) {
    throw std::runtime_error(
        "project metadata field '" + std::string(field) + "' is missing: " + path_to_utf8(path)
    );
  }
  auto value = body.at(field).get<std::string>();
  if (value.empty()) {
    throw std::runtime_error(
        "project metadata field '" + std::string(field) + "' is empty: " + path_to_utf8(path)
    );
  }
  return value;
}

void require_version_one(const nlohmann::json& body, const std::filesystem::path& path) {
  if (!body.contains("version") || !body.at("version").is_number_integer() ||
      body.at("version").get<int>() != 1) {
    throw std::runtime_error("unsupported project metadata version: " + path_to_utf8(path));
  }
}

std::string encoded(const holder::model::Project& project, const std::string& plain) {
  if (project.privacy_mode != "encrypted_git") return plain;
  if (!project.project_key_id.has_value() || project.project_key_id->empty())
    throw std::invalid_argument("encrypted project must have project_key_id");
  return holder::privacy::encrypt_project_blob(project.project_id, *project.project_key_id, plain);
}

nlohmann::json manifest_body(const holder::model::Project& project) {
  if (project.project_id.empty() || project.name.empty()) {
    throw std::invalid_argument("project manifest requires project_id and name");
  }
  nlohmann::json body = {
      {"version", 1}, // LCOV_EXCL_LINE - GCC assigns no counter to this executed initializer.
      {"project_id", project.project_id},
      {"name", project.name},
      // LCOV_EXCL_START - gcov artefact: multi-line initializer is executed but never counted.
      {"id_scheme", holder::model::to_string(project.id_scheme)},
      // LCOV_EXCL_STOP
      {"created_at", project.created_at},
      {"updated_at", project.updated_at},
  };
  if (project.git_provider.has_value()) {
    body["git_provider"] = *project.git_provider;
  }
  return body;
}

// What the manifest here says besides what a Project holds: its settings, and anything a newer
// version of Holder added.
void keep_other_fields(const holder::model::Project& project, nlohmann::json& body) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(
          path_from_utf8(project.root_path) / kProjectManifestPath,
          ec
      ))
    return;
  try {
    const auto existing = read_manifest_body(project);
    for (const auto& [field, value] : existing.items()) {
      // These are gone because the project no longer has one, or never belonged here.
      if (field == "git_provider" || field == "git_remote_url") continue;
      if (!body.contains(field)) body[field] = value;
    }
  } catch (const std::exception& error) {
    spdlog::warn("Can't keep what a project's settings said: {}", error.what());
  }
}

holder::model::Project read_bootstrap(const std::filesystem::path& root_path) {
  const auto bootstrap_path = root_path / kProjectBootstrapPath;

  const auto bootstrap = nlohmann::json::parse(read_file(bootstrap_path));
  require_version_one(bootstrap, bootstrap_path);

  holder::model::Project project;
  project.root_path = path_to_utf8(root_path);
  project.project_id = required_nonempty_string(bootstrap, "project_id", bootstrap_path);
  project.privacy_mode = required_nonempty_string(bootstrap, "mode", bootstrap_path);
  if (project.privacy_mode != "plain" && project.privacy_mode != "encrypted_git") {
    throw std::runtime_error(
        "unsupported project privacy mode '" + project.privacy_mode +
        "': " + path_to_utf8(bootstrap_path)
    );
  }
  if (bootstrap.contains("key_id") && bootstrap.at("key_id").is_string() &&
      !bootstrap.at("key_id").get<std::string>().empty()) {
    project.project_key_id = bootstrap.at("key_id").get<std::string>();
  }
  if (project.privacy_mode == "encrypted_git" && !project.project_key_id.has_value()) {
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::KeyMaterialMissing,
        "encrypted project bootstrap has no key_id: " + path_to_utf8(bootstrap_path)
    );
  }
  return project;
}

} // namespace

std::string render_project_bootstrap(const holder::model::Project& project) {
  if (project.project_id.empty()) {
    throw std::invalid_argument("project_id must not be empty");
  }
  if (project.privacy_mode != "plain" && project.privacy_mode != "encrypted_git") {
    throw std::invalid_argument("unsupported project privacy mode: " + project.privacy_mode);
  }
  if (project.privacy_mode == "encrypted_git" &&
      (!project.project_key_id.has_value() || project.project_key_id->empty())) {
    throw std::invalid_argument("encrypted project must have project_key_id");
  }

  nlohmann::json body = {
      {"version", 1}, // LCOV_EXCL_LINE - GCC assigns no counter to this executed initializer.
      {"project_id", project.project_id},
      {"mode", project.privacy_mode},
  };
  if (project.project_key_id.has_value() && !project.project_key_id->empty()) {
    body["key_id"] = *project.project_key_id;
  }
  return body.dump(2) + '\n';
}

std::string render_project_manifest(const holder::model::Project& project) {
  return encoded(project, manifest_body(project).dump(2) + '\n');
}

nlohmann::json read_manifest_body(const holder::model::Project& project) {
  auto text = read_file(path_from_utf8(project.root_path) / kProjectManifestPath);
  if (project.privacy_mode == "encrypted_git") {
    text = holder::privacy::decrypt_project_blob(
        project.project_id,
        project.project_key_id.value_or(""),
        text
    );
  }
  auto body = nlohmann::json::parse(text);
  if (!body.is_object() || body.value("project_id", std::string{}) != project.project_id)
    throw std::runtime_error("project metadata names another project: " + project.root_path);
  return body;
}

void write_manifest_body(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const nlohmann::json& body
) {
  git.write_file(kProjectManifestPath, encoded(project, body.dump(2) + '\n'));
  git.stage_path(kProjectManifestPath);
}

std::string project_readme() {
  return R"(# Holder

This folder belongs to Holder (https://www.holder.team). It keeps what
Holder needs to know about this project, so every device that syncs it
agrees:

- `privacy.json` — which project this is, and whether its cards are
  encrypted.
- `project.json` — the project's name and settings.
- `devices/` — the devices that have been allowed to sync it, and who
  allowed them.
- `home/` — only in the project that is your Home, which is private to
  you: what Holder keeps there for you, encrypted.

Please don't edit, move or delete these files by hand. Holder writes them
as you use it, and other devices rely on them. To change a setting, use
Holder.

If this project's cards are encrypted, the files in `cards/` are only
readable in Holder, with the project's key.
)";
}

void write_project_manifest(holder::git::GitOps& git, const holder::model::Project& project) {
  auto operation = git.lock_operation(path_from_utf8(project.root_path));
  if (project.privacy_mode != "encrypted_git" && holder::home::is_any_home(project))
    throw std::invalid_argument("Home has to stay encrypted");
  if (is_unread(path_from_utf8(project.root_path)))
    throw std::runtime_error("the project hasn't been read since its key was missing");
  git.open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url && !project.git_remote_url->empty())
    git.set_remote("origin", *project.git_remote_url);
  git.write_file(kProjectBootstrapPath, render_project_bootstrap(project));
  git.stage_path(kProjectBootstrapPath);
  auto body = manifest_body(project);
  keep_other_fields(project, body);
  write_manifest_body(git, project, body);
  // Only when nothing at all is there: a symlink, even a dangling one, is never followed, since a
  // synced repository could point it outside the project.
  std::error_code readme_error;
  const auto readme = std::filesystem::symlink_status(
      path_from_utf8(project.root_path) / kProjectReadmePath,
      readme_error
  );
  if (readme.type() == std::filesystem::file_type::not_found) {
    git.write_file(kProjectReadmePath, project_readme());
    git.stage_path(kProjectReadmePath);
  }
}

void mark_pending_recovery(const std::filesystem::path& root_path, const std::string& project_id) {
  std::ofstream marker(root_path / kPendingRecoveryPath, std::ios::binary | std::ios::trunc);
  marker << project_id;
  marker.close();
  if (!marker) throw std::runtime_error("can't mark the project as waiting for its first sync");
}

std::string pending_recovery_id(const std::filesystem::path& root_path) {
  std::ifstream marker(root_path / kPendingRecoveryPath, std::ios::binary);
  std::string id;
  std::getline(marker, id);
  return id;
}

void mark_import_waiting(const holder::model::Project& project) {
  // One that Home brings back needs nothing more.
  if (!pending_recovery_id(path_from_utf8(project.root_path)).empty()) return;
  nlohmann::json record{
      {"project_id", project.project_id},
      {"name", project.name},
      {"privacy_mode", project.privacy_mode},
      {"id_scheme", holder::model::to_string(project.id_scheme)},
      {"created_at", project.created_at},
      {"updated_at", project.updated_at}
  };
  if (project.git_remote_url) record["git_remote_url"] = *project.git_remote_url;
  if (project.git_provider) record["git_provider"] = *project.git_provider;
  if (project.project_key_id) record["project_key_id"] = *project.project_key_id;
  // The first line is empty, as Home doesn't bring this one back.
  holder::core::RealFs().write_file(
      path_from_utf8(project.root_path) / kPendingRecoveryPath,
      "\n" + record.dump() + "\n"
  );
}

std::optional<holder::model::Project> waiting_import(const std::filesystem::path& root_path) {
  std::ifstream marker(root_path / kPendingRecoveryPath, std::ios::binary);
  std::string line;
  if (!std::getline(marker, line) || !line.empty() || !std::getline(marker, line))
    return std::nullopt;
  try {
    const auto record = nlohmann::json::parse(line);
    const auto optional = [&](const char* field) {
      return record.contains(field) ? std::optional(record[field].get<std::string>())
                                    : std::nullopt;
    };
    holder::model::Project project;
    project.project_id = record.at("project_id").get<std::string>();
    project.name = record.at("name").get<std::string>();
    project.root_path = path_to_utf8(root_path);
    project.git_remote_url = optional("git_remote_url");
    project.git_provider = optional("git_provider");
    project.privacy_mode = record.at("privacy_mode").get<std::string>();
    project.project_key_id = optional("project_key_id");
    project.id_scheme =
        holder::model::id_scheme_from_string(record.at("id_scheme").get<std::string>()).value();
    project.created_at = record.at("created_at").get<long long>();
    project.updated_at = record.at("updated_at").get<long long>();
    return project;
  } catch (const std::exception& error) {
    spdlog::warn("Can't read what is waiting in {}: {}", path_to_utf8(root_path), error.what());
    return std::nullopt;
  }
}

void mark_deleted_here(const std::filesystem::path& root_path) {
  std::error_code ec;
  if (!std::filesystem::is_directory(root_path / ".git", ec)) return;
  holder::core::RealFs().write_file(root_path / kDeletedHerePath, "");
}

bool is_deleted_here(const std::filesystem::path& root_path) {
  std::error_code ec;
  return std::filesystem::exists(root_path / kDeletedHerePath, ec);
}

void clear_deleted_here(const std::filesystem::path& root_path) {
  std::error_code ec;
  std::filesystem::remove(root_path / kDeletedHerePath, ec);
}

void mark_unread(const std::filesystem::path& root_path) {
  holder::core::RealFs().write_file(root_path / kUnreadPath, "");
}

bool is_unread(const std::filesystem::path& root_path) {
  std::error_code ec;
  return std::filesystem::exists(root_path / kUnreadPath, ec);
}

void clear_unread(const std::filesystem::path& root_path) {
  std::error_code ec;
  std::filesystem::remove(root_path / kUnreadPath, ec);
}

bool may_be_project(const std::filesystem::path& root_path, const std::string& project_id) {
  for (const auto* path : {kProjectBootstrapPath, kProjectManifestPath}) {
    std::ifstream in(root_path / path, std::ios::binary);
    if (!in) continue;
    const auto body = nlohmann::json::parse(in, nullptr, false);
    const auto id = body.is_object() ? body.find("project_id") : body.end();
    if (id != body.end() && id->is_string()) return *id == project_id;
  }
  return true;
}

holder::model::Project read_project_manifest(const std::filesystem::path& root_path) {
  const auto manifest_path = root_path / kProjectManifestPath;
  auto project = read_bootstrap(root_path);

  auto manifest_text = read_file(manifest_path);
  if (project.privacy_mode == "encrypted_git") {
    manifest_text = holder::privacy::decrypt_project_blob(
        project.project_id,
        *project.project_key_id,
        manifest_text
    );
  }
  const auto manifest = nlohmann::json::parse(manifest_text);
  require_version_one(manifest, manifest_path);
  const auto manifest_project_id = required_nonempty_string(manifest, "project_id", manifest_path);
  if (manifest_project_id != project.project_id) {
    throw std::runtime_error(
        "project manifest id does not match bootstrap: " + path_to_utf8(manifest_path)
    );
  }
  project.name = required_nonempty_string(manifest, "name", manifest_path);
  if (manifest.contains("id_scheme")) {
    if (!manifest.at("id_scheme").is_string()) {
      throw std::runtime_error(
          "project metadata field 'id_scheme' is not a string: " + path_to_utf8(manifest_path)
      );
    }
    const auto id_scheme = holder::model::id_scheme_from_string(
        manifest.at("id_scheme").get<std::string>()
    );
    if (!id_scheme.has_value()) {
      throw std::runtime_error(
          "unsupported project id scheme '" + manifest.at("id_scheme").get<std::string>() +
          "': " + path_to_utf8(manifest_path)
      );
    }
    project.id_scheme = *id_scheme;
  } else {
    project.id_scheme = holder::model::IdScheme::Uuid4;
  }
  project.created_at = manifest.at("created_at").get<long long>();
  project.updated_at = manifest.at("updated_at").get<long long>();
  if (manifest.contains("git_provider") && manifest.at("git_provider").is_string()) {
    project.git_provider = manifest.at("git_provider").get<std::string>();
  }
  project.git_remote_url = holder::git::GitRepo::saved_remote_url(root_path, "origin");
  if (!project.git_remote_url && manifest.contains("git_remote_url") &&
      manifest.at("git_remote_url").is_string()) {
    project.git_remote_url = manifest.at("git_remote_url").get<std::string>();
  }
  return project;
}

holder::model::Project describe_without_key(const std::filesystem::path& root_path) {
  auto project = read_bootstrap(root_path);
  project.name = holder::core::name_from_folder(root_path);
  project.git_remote_url = holder::git::GitRepo::saved_remote_url(root_path, "origin");
  return project;
}

bool has_project_manifest(const std::filesystem::path& root_path) {
  return std::filesystem::is_regular_file(root_path / kProjectBootstrapPath) &&
         std::filesystem::is_regular_file(root_path / kProjectManifestPath);
}

} // namespace holder::project
