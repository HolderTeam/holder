#include "home/ShareHome.h"

#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "message/SshPublicKey.h"
#include "model/AccessDeniedError.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectPaths.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "sync/ProjectSyncOperation.h"
#include "text/Ascii.h"
#include "text/Unicode.h"

#include <nlohmann/json.hpp>
#include <sodium.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace holder::home {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kLongestHomeName = 200;

using holder::model::ConflictError;
using holder::model::Project;
using nlohmann::json;

void erase(std::string& text) {
  sodium_memzero(text.data(), text.size());
  text.clear();
}

// Erases it however the scope ends.
class Erased {
 public:
  explicit Erased(std::string& text)
      : text_(text) {}
  ~Erased() { erase(text_); }
  Erased(const Erased&) = delete;
  Erased& operator=(const Erased&) = delete;

 private:
  std::string& text_;
};

// Every device has GitHub's own keys, so none comes from a code.
bool is_github(const std::string& host) { return host == "github.com" || host == "ssh.github.com"; }

void sync_home(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    long long now
) {
  holder::index::FtsIndexer fts(db);
  const auto synced = holder::sync::run_project_sync(
      db,
      &fts,
      git,
      project_id,
      {.pull = true, .push = true, .branch = "", .now = now}
  );
  if (!synced.succeeded())
    throw std::runtime_error(
        synced.pull.error_message.value_or(synced.push.error_message.value_or("Home couldn't sync"))
    );
}

Project home_to_share(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto home = std::ranges::find_if(projects, is_home);
  if (home == projects.end()) throw ConflictError("this device has no Home");
  const auto synced = holder::project::ProjectSyncRepo(db).get(home->project_id);
  if (!home->git_remote_url || home->git_remote_url->empty() || !home->project_key_id ||
      fs::exists(path_from_utf8(home->root_path) / holder::project::kPendingRecoveryPath) ||
      !synced || (!synced->last_push_at && !synced->last_pull_at))
    throw ConflictError("Home has to sync before another device can join it");
  if (holder::git::remote_for_sharing(home->git_remote_url)->starts_with("http://"))
    throw ConflictError(
        "Home syncs over http, which others on the network can read. Change its address to https"
    );
  // Now rather than once the number was typed.
  (void)holder::privacy::load_project_key_bytes(home->project_id, *home->project_key_id);
  return *home;
}

HomeToJoin described(const Project& home, const fs::path& data_folder) {
  HomeToJoin out;
  out.address = holder::git::remote_for_sharing(home.git_remote_url).value_or("");
  out.computer = name_of_this_device(data_folder);
  out.home_code = home.project_id.substr(home.project_id.rfind('-') + 1);
  if (const auto server = holder::git::ssh_server(out.address);
      server && !is_github(server->first)) {
    out.server_keys =
        holder::git::known_keys(holder::git::known_servers_file(), server->first, server->second);
    // Another program can have written anything there.
    std::erase_if(out.server_keys, [](const std::string& key) {
      const auto space = std::min(key.find(' '), key.size() - 1);
      return !holder::message::is_complete_ssh_key(
          std::string_view(key).substr(0, space),
          std::string_view(key).substr(space + 1)
      );
    });
    // An RSA key makes the code much bigger, so only when there's no other.
    const auto rsa = [](const std::string& key) {
      return key.starts_with("ssh-rsa ");
    };
    if (!std::ranges::all_of(out.server_keys, rsa)) std::erase_if(out.server_keys, rsa);
  }
  return out;
}

// Trusts the server by the code, once it has proved over SSH that it has one of the keys in it.
// Until then nothing trusts it, as the code can come from anybody.
void trust_server_in(const HomeToJoin& home, const holder::git::RemoteAccess& access) {
  const auto server = holder::git::ssh_server(home.address);
  if (!server || is_github(server->first) || home.server_keys.empty()) return;
  const auto& [host, port] = *server;
  const auto file = holder::git::known_servers_file();
  if (!holder::git::known_keys(file, host, port).empty()) return;
  const auto git = holder::git::default_remote_git();
  const auto shown = git->probe(home.address, access).server;
  // Without a key, what went wrong comes up again when asking.
  if (!shown || shown->host != host || shown->port != port) return;
  const auto in_code = [&](const std::string& key) {
    return std::ranges::find(home.server_keys, key) != home.server_keys.end();
  };
  const auto kind_in_code = [&](const std::string& key) {
    return std::ranges::any_of(home.server_keys, [&](const std::string& known) {
      return known.starts_with(key.substr(0, key.find(' ') + 1));
    });
  };
  // A server has a key of each kind, and shows this device another one than the code has.
  const auto key = kind_in_code(shown->key)
                       ? shown->key
                       : git->key_like(host, port, home.server_keys).value_or("");
  if (in_code(key)) {
    holder::git::trust_new_server(file, host, port, {key});
    return;
  }
  if (!key.empty()) throw ConflictError("the Git server isn't the one your other device knows");
  throw ConflictError(
      "the Git server showed a kind of key that your other device doesn't have, so Holder can't tell "
      "whether it's the right server"
  );
}

// Why the server refuses this device, if that is what [message] says. Then trying again is no use
// before the person has changed something there.
std::optional<std::string> refusal(const std::string& message) {
  const std::string no_repository =
      "the Git server let this device in, but shows it no such repository";
  switch (holder::git::classify_push_error(message)) {
  case holder::git::PushStatus::AuthFailed:
    return "the Git server doesn't know this device yet";
  case holder::git::PushStatus::NotFound:
    return no_repository;
  default:
    break;
  }
  std::string lower = message;
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
    return static_cast<char>(holder::text::ascii::to_lower(c));
  });
  // So do Forgejo and Gitea, to somebody who could have made it.
  if (lower.find("push to create") != std::string::npos) return no_repository;
  // As Forgejo and Gitea, GitLab, and GitHub say it.
  for (const auto* text :
       {"not authorized to", "not allowed to", "write access", "read only", "denied to"})
    if (lower.find(text) != std::string::npos)
      return "the Git server let this device in, but not to change this repository";
  return std::nullopt;
}

// Whether to store the key that came. Never over one this device has, nor for a project that lost
// its own: anybody can read a project's two IDs in its repository.
bool needs_key(const Project& project, bool is_here, const std::string& key) {
  // One that another code brought, and that hasn't opened anything.
  const bool unproven = is_here && key_is_unproven(project);
  std::string own;
  const Erased erased(own);
  try {
    own = holder::privacy::export_project_key(project.project_id, *project.project_key_id);
  } catch (const holder::privacy::PrivacyError& error) {
    if (error.code() != holder::privacy::PrivacyErrorCode::KeyMaterialMissing) throw;
    if (is_here && !unproven)
      throw ConflictError("this device already has that Home, but not its key. Import its recovery "
                          "key instead");
    return true;
  }
  if (own == key) return false;
  if (!unproven) throw ConflictError("this device has another key for the Home in that code");
  return true;
}

} // namespace

HomeInvitation::HomeInvitation(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    holder::git::RemoteAccess access,
    fs::path folder,
    long long now
)
    : db_(db),
      git_(git),
      home_(home_to_share(db)),
      invitation_(
          [&] {
            DeviceMessages::remove_old(folder, *home_.git_remote_url, access, now);
            return described(home_, db_.path().parent_path());
          }(),
          now
      ),
      messages_(folder, *home_.git_remote_url, invitation_.id(), access) {}

HomeInvitation::Step HomeInvitation::check(long long now) {
  if (sent_) return Step::Sent;
  if (!opens_home_.empty()) {
    // First, so that no device can have the key and not be in the list.
    if (!device_id_.empty()) {
      note_device_being_added(git_, home_, device_id_, device_name(), now);
      noted_at_ = now;
      without_key_ = std::exchange(device_id_, {});
    }
    if (!listed_) sync_home(db_, git_, home_.project_id, now);
    listed_ = true;
    without_key_.clear();
    messages_.send(asked_, DeviceMessages::Kind::Home, opens_home_, now);
    opens_home_.clear();
    sent_ = true;
    return Step::Sent;
  }
  if (invitation_.ended(now)) return Step::Ended;
  for (const auto& [request, value] : messages_.asked()) {
    std::string answer;
    const auto result = invitation_.receive_request(request, answer, now);
    if (result == DeviceInvitation::Request::Ended) return Step::Ended;
    if (result != DeviceInvitation::Request::Answered) continue;
    if (request != asked_) {
      asked_ = request;
      answer_ = answer;
    }
    if (value && invitation_.receive_value(*value, now) == DeviceInvitation::Request::Ended)
      return Step::Ended;
  }
  if (!answer_.empty()) {
    messages_.send(asked_, DeviceMessages::Kind::Answer, answer_, now);
    answer_.clear();
  }
  return invitation_.has_number() ? Step::WaitingForNumber : Step::WaitingForDevice;
}

DeviceInvitation::Typed HomeInvitation::confirm(const std::string& typed, long long now) {
  const auto current = holder::project::ProjectRepo(db_).get(home_.project_id);
  if (!current || !is_home(*current)) throw ConflictError("this device's Home has changed");
  // Home's key only comes out for the right number.
  std::string message;
  if (!invitation_.is_number(typed)) return invitation_.confirm(typed, "", message, now);
  const auto id = holder::identity::uuid_v4();
  auto text = json{
      {"project_id", home_.project_id},
      {"project_key_id", *home_.project_key_id},
      {"key", holder::privacy::export_project_key(home_.project_id, *home_.project_key_id)},
      {"id_scheme", holder::model::to_string(home_.id_scheme)},
      {"name", holder::text::utf8_prefix(home_.name, kLongestHomeName)},
      {"device_id", id},
  };
  const Erased key(text["key"].get_ref<std::string&>());
  auto opens_home = text.dump();
  const Erased whole(opens_home);
  const auto result = invitation_.confirm(typed, opens_home, message, now);
  if (result != DeviceInvitation::Typed::Right) return result;
  opens_home_ = std::move(message);
  device_id_ = id;
  check(now);
  return result;
}

void HomeInvitation::cancel() {
  invitation_.end();
  opens_home_.clear();
  if (!without_key_.empty()) {
    try {
      remove_home_device(git_, home_, without_key_, noted_at_);
      without_key_.clear();
    } catch (const std::exception& error) {
      spdlog::warn("Can't take a device that wasn't added off the list: {}", error.what());
    }
  }
  if (!sent_) messages_.remove();
}

void HomeJoining::ask(
    holder::git::RemoteAccess access,
    fs::path folder,
    const std::string& device_name,
    long long now
) {
  trust_server_in(home(), access);
  messages_.emplace(std::move(folder), home().address, joining_.id(), std::move(access));
  request_ = joining_.request(device_name);
  asked_at_ = now;
  try {
    messages_->ask(request_, now);
  } catch (const ConflictError&) {
    throw;
  } catch (const std::runtime_error& error) {
    const auto why = refusal(error.what());
    if (!why) throw;
    spdlog::info("Joining Home: the Git server refused this device: {}", error.what());
    throw holder::model::AccessDeniedError(*why);
  }
}

HomeJoining::~HomeJoining() {
  if (opens_home_) erase(*opens_home_);
}

std::optional<std::string> HomeJoining::look() {
  const auto found = messages_->answers_to(request_);
  if (found.answer) {
    const auto value = joining_.receive_answer(*found.answer);
    if (joining_.ended())
      throw ConflictError("somebody else answered this code too, so this device didn't join");
    if (value && !value_sent_) {
      messages_->send(request_, DeviceMessages::Kind::Value, *value, asked_at_);
      value_sent_ = true;
    }
  }
  return found.home;
}

std::optional<std::string> HomeJoining::number() {
  if (!messages_) return std::nullopt;
  if (!value_sent_) look();
  // The other device needs that value before it knows the number.
  return value_sent_ ? std::optional(joining_.number()) : std::nullopt;
}

bool HomeJoining::has_arrived() {
  if (messages_ && !opens_home_)
    if (const auto message = look()) opens_home_ = joining_.receive_home(*message);
  return opens_home_.has_value();
}

std::optional<Project> HomeJoining::receive(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const fs::path& projects_root,
    const fs::path& registry_path,
    long long now
) {
  if (!has_arrived()) return std::nullopt;
  auto body = json::parse(*opens_home_);
  Project project;
  project.project_id = body.at("project_id").get<std::string>();
  project.project_key_id = body.at("project_key_id").get<std::string>();
  project.name = holder::text::utf8_prefix(body.at("name").get<std::string>(), kLongestHomeName);
  if (project.name.empty()) project.name = "Home";
  project.privacy_mode = "encrypted_git";
  project.git_remote_url = home().address;
  project.created_at = project.updated_at = now;
  const auto scheme = holder::model::id_scheme_from_string(body.at("id_scheme").get<std::string>());
  if (!scheme) throw std::runtime_error("the other device's Holder is too new for this one");
  project.id_scheme = *scheme;
  auto& key = body.at("key").get_ref<std::string&>();
  const Erased erased(key);
  const auto device_id = body.at("device_id").get<std::string>();
  // Whoever made the code chose all of this.
  if (!holder::identity::is_valid_uuid(project.project_id) ||
      !holder::identity::is_valid_uuid(*project.project_key_id) ||
      !holder::identity::is_valid_uuid(device_id))
    throw ConflictError("the other device sent something that isn't a Home");

  holder::project::ProjectRepo repo(db);
  if (auto here = repo.get(project.project_id)) {
    if (here->privacy_mode != project.privacy_mode ||
        here->project_key_id != project.project_key_id)
      throw ConflictError("this device has a different project in Home's place");
    // Only one that this is joining already, as when Holder was stopped halfway. Anybody who shares
    // another project with this device has its IDs and its key too.
    if (!fs::exists(path_from_utf8(here->root_path) / kJoinedHomePath) || !here->git_remote_url ||
        !holder::git::same_repository(*here->git_remote_url, home().address))
      throw ConflictError("this device already has that project, so it can't join it as a Home");
    project = std::move(*here);
  } else {
    project.root_path = holder::core::unique_project_root(
        projects_root,
        holder::core::slugify(project.name),
        repo.list()
    );
  }
  const auto operation = git.lock_operation(path_from_utf8(project.root_path));
  const bool is_new = !repo.get(project.project_id);
  const bool brings_key = needs_key(project, !is_new, key);
  if (is_new) {
    git.open_or_init(path_from_utf8(project.root_path));
    // Before the project: without it, a commit made here would start a history of its own.
    holder::project::mark_import_waiting(project);
    git.set_remote("origin", *project.git_remote_url);
  }
  // So that it becomes this device's Home even if Holder is stopped before its cards are here. This
  // too before the project, which would otherwise stay as one like any other.
  if (!is_home(project) && (is_new || brings_key))
    holder::core::RealFs().write_file(
        path_from_utf8(project.root_path) / kJoinedHomePath,
        brings_key ? kKeyCameAlong : ""
    );
  if (is_new) repo.create(project);
  // Last, as it goes together with the project.
  if (brings_key)
    holder::privacy::import_project_key(project.project_id, *project.project_key_id, key);
  remember_this_device(project, device_id);
  if (!registry_path.empty()) holder::core::ProjectRegistry(registry_path).restore(project);
  erase(*opens_home_);
  opens_home_.reset();
  try {
    messages_->remove();
  } catch (const std::exception& error) {
    // The next code clears them.
    spdlog::warn("Can't clear the messages that added this device: {}", error.what());
  }
  return project;
}

} // namespace holder::home
