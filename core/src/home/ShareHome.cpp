#include "home/ShareHome.h"

#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "identity/Uuid.h"
#include "message/SshPublicKey.h"
#include "model/ConflictError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectPaths.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"

#include <nlohmann/json.hpp>
#include <sodium.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::ConflictError;
using holder::model::Project;
using nlohmann::json;

void erase(std::string& text) {
  sodium_memzero(text.data(), text.size());
  text.clear();
}

Project home_to_share(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto home = std::ranges::find_if(projects, is_home);
  if (home == projects.end()) throw ConflictError("this device has no Home");
  const auto synced = holder::project::ProjectSyncRepo(db).get(home->project_id);
  if (!home->git_remote_url || home->git_remote_url->empty() || !home->project_key_id ||
      fs::exists(fs::path(home->root_path) / holder::project::kPendingRecoveryPath) || !synced ||
      (!synced->last_push_at && !synced->last_pull_at))
    throw ConflictError("Home has to sync before another device can join it");
  // Now rather than once the number was typed.
  (void)holder::privacy::load_project_key_bytes(home->project_id, *home->project_key_id);
  return *home;
}

HomeToJoin described(const Project& home) {
  HomeToJoin out;
  out.address = holder::git::remote_for_sharing(home.git_remote_url).value_or("");
  // Every device has GitHub's.
  if (const auto server = holder::git::ssh_server(out.address);
      server && server->first != "github.com")
    for (const auto& key :
         holder::git::known_keys(holder::git::known_servers_file(), server->first, server->second))
      out.server_fingerprints.push_back(holder::message::ssh_key_fingerprint(key));
  return out;
}

void trust_server_in(const HomeToJoin& home, const holder::git::RemoteAccess& access) {
  const auto server = holder::git::ssh_server(home.address);
  if (!server || home.server_fingerprints.empty()) return;
  const auto file = holder::git::known_servers_file();
  if (!holder::git::known_keys(file, server->first, server->second).empty()) return;
  const auto probed = holder::git::default_remote_git()->probe(home.address, access);
  // Any other problem comes up again when asking.
  if (probed.status != holder::git::RemoteProbeStatus::UnknownServer || !probed.server) return;
  const auto shown = holder::message::ssh_key_fingerprint(probed.server->key);
  if (std::ranges::find(home.server_fingerprints, shown) == home.server_fingerprints.end())
    throw ConflictError("the Git server isn't the one your other device knows");
  holder::git::trust_new_server(file, server->first, server->second, {probed.server->key});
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
            return described(home_);
          }(),
          now
      ),
      messages_(folder, *home_.git_remote_url, invitation_.id(), access) {}

HomeInvitation::Step HomeInvitation::check(long long now) {
  if (sent_) return Step::Sent;
  if (!opens_home_.empty()) {
    // First, so that no device can have the key and not be in the list.
    if (!device_id_.empty()) note_device_being_added(git_, home_, device_id_, device_name(), now);
    device_id_.clear();
    messages_.answer(asked_, DeviceMessages::Answer::Home, opens_home_, now);
    opens_home_.clear();
    sent_ = true;
    return Step::Sent;
  }
  if (invitation_.ended(now)) return Step::Ended;
  for (const auto& request : messages_.requests()) {
    std::string answer;
    const auto result = invitation_.receive_request(request, answer, now);
    if (result == DeviceInvitation::Request::Ended) return Step::Ended;
    if (result != DeviceInvitation::Request::Answered || request == asked_) continue;
    asked_ = request;
    number_ = answer;
  }
  if (asked_.empty()) return Step::WaitingForDevice;
  if (!number_.empty()) {
    messages_.answer(asked_, DeviceMessages::Answer::Number, number_, now);
    number_.clear();
  }
  return Step::WaitingForNumber;
}

DeviceInvitation::Typed HomeInvitation::confirm(const std::string& typed, long long now) {
  const auto current = holder::project::ProjectRepo(db_).get(home_.project_id);
  if (!current || !is_home(*current)) throw ConflictError("this device's Home has changed");
  const auto id = holder::identity::uuid_v4();
  auto text = json{
      {"project_id", home_.project_id},
      {"project_key_id", *home_.project_key_id},
      {"key", holder::privacy::export_project_key(home_.project_id, *home_.project_key_id)},
      {"id_scheme", holder::model::to_string(home_.id_scheme)},
      {"name", home_.name},
      {"device_id", id},
  };
  auto opens_home = text.dump();
  erase(text["key"].get_ref<std::string&>());
  std::string message;
  const auto result = invitation_.confirm(typed, opens_home, message, now);
  erase(opens_home);
  if (result != DeviceInvitation::Typed::Right) return result;
  opens_home_ = std::move(message);
  device_id_ = id;
  check(now);
  return result;
}

void HomeInvitation::cancel() {
  invitation_.end();
  opens_home_.clear();
  if (!sent_) messages_.remove();
}

void HomeJoining::ask(
    holder::git::RemoteAccess access,
    fs::path folder,
    const std::string& device_name,
    long long now
) {
  if (!messages_) {
    trust_server_in(home(), access);
    messages_.emplace(std::move(folder), home().address, joining_.id(), std::move(access));
  }
  request_ = joining_.request(device_name);
  messages_->ask(request_, now);
}

std::optional<std::string> HomeJoining::number() {
  if (number_ || !messages_) return number_;
  if (const auto answer = messages_->answer_to(request_, DeviceMessages::Answer::Number))
    number_ = joining_.receive_number(*answer);
  return number_;
}

std::optional<Project> HomeJoining::receive(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const fs::path& projects_root,
    const fs::path& registry_path,
    long long now
) {
  if (!opens_home_) {
    if (!number()) return std::nullopt;
    const auto message = messages_->answer_to(request_, DeviceMessages::Answer::Home);
    if (message) opens_home_ = joining_.receive_home(*message);
    if (!opens_home_) return std::nullopt;
  }
  auto body = json::parse(*opens_home_);
  Project project;
  project.project_id = body.at("project_id").get<std::string>();
  project.project_key_id = body.at("project_key_id").get<std::string>();
  project.name = body.at("name").get<std::string>();
  project.privacy_mode = "encrypted_git";
  project.git_remote_url = home().address;
  project.created_at = project.updated_at = now;
  const auto scheme = holder::model::id_scheme_from_string(body.at("id_scheme").get<std::string>());
  if (!scheme) throw std::runtime_error("the other device's Holder is too new for this one");
  project.id_scheme = *scheme;

  holder::project::ProjectRepo repo(db);
  if (auto here = repo.get(project.project_id)) {
    if (here->privacy_mode != project.privacy_mode ||
        here->project_key_id != project.project_key_id)
      throw ConflictError("this device has a different project in Home's place");
    project = std::move(*here);
  } else {
    project.root_path = holder::core::unique_project_root(
        projects_root,
        holder::core::slugify(project.name),
        repo.list()
    );
  }
  auto& key = body.at("key").get_ref<std::string&>();
  holder::privacy::import_project_key(project.project_id, *project.project_key_id, key);
  erase(key);
  const auto operation = git.lock_operation(project.root_path);
  if (!repo.get(project.project_id)) {
    git.open_or_init(project.root_path);
    // Before the project: without it, a commit made here would start a history of its own.
    holder::project::mark_import_waiting(project);
    git.set_remote("origin", *project.git_remote_url);
    repo.create(project);
  }
  remember_this_device(project, body.at("device_id").get<std::string>());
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
