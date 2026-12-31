#include "home/ShareHome.h"

#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "message/SshPublicKey.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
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
      server && server->first != "github.com") {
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

// A server has several keys, and shows one of a kind that known_hosts has for it. So this adds each
// key in turn, and keeps the first that the server proves to have.
void trust_server_in(const HomeToJoin& home, const holder::git::RemoteAccess& access) {
  using Status = holder::git::RemoteProbeStatus;
  const auto server = holder::git::ssh_server(home.address);
  if (!server) return;
  const auto& [host, port] = *server;
  const auto file = holder::git::known_servers_file();
  if (!holder::git::known_keys(file, host, port).empty()) return;
  bool showed_another = false;
  for (const auto& key : home.server_keys) {
    holder::git::trust_new_server(file, host, port, {key});
    // The file says something else about it, such as @revoked.
    if (holder::git::known_keys(file, host, port).empty()) return;
    holder::git::RemoteProbeResult probed;
    try {
      probed = holder::git::default_remote_git()->probe(home.address, access);
    } catch (...) { // LCOV_EXCL_START - only when libgit2 can't start.
      holder::git::forget_server_key(file, {host, port, key});
      throw;
    } // LCOV_EXCL_STOP
    // These come after the server's key was checked.
    if (probed.status == Status::Reachable || probed.status == Status::AuthFailed ||
        probed.status == Status::NotFound)
      return;
    holder::git::forget_server_key(file, {host, port, key});
    // It comes up again when asking.
    if (probed.status == Status::NetworkError) return;
    showed_another = showed_another || probed.server.has_value();
  }
  if (showed_another) throw ConflictError("the Git server isn't the one your other device knows");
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
  trust_server_in(home(), access);
  messages_.emplace(std::move(folder), home().address, joining_.id(), std::move(access));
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
  // So that it becomes this device's Home even if Holder is stopped before its cards are here.
  if (!is_home(project))
    holder::core::RealFs().write_file(fs::path(project.root_path) / kJoinedHomePath, "");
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
