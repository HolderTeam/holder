// The contract's project device operations (contract/interface/projects/devices.py): the devices
// a project's devices gave access to its Git repository, one file each under .holder/devices/, so
// two devices recording at once merge without a conflict.
#include "api/Contract.h"
#include "platform/Fs.h"

#include "api/CoreErrors.h"

#include "capi/Context.h"
#include "git/GitOps.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

constexpr const char* kDevicesDir = ".holder/devices";

holder::model::Project find(holder_context& context, const std::string& project_id) {
  auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("project not found: " + project_id);
  return std::move(*project);
}

std::filesystem::path device_path(long long deploy_key_id) {
  return std::filesystem::path(kDevicesDir) / (std::to_string(deploy_key_id) + ".json");
}

bool encrypted(const holder::model::Project& project) {
  return project.privacy_mode == "encrypted_git";
}

template <class T> void put(nlohmann::json& body, const char* key, const std::optional<T>& value) {
  if (value) body[key] = *value;
}

std::string render(const holder::model::Project& project, const ProjectDevice& device) {
  nlohmann::json body = {
      {"version", 1},
      {"deploy_key_id", device.deploy_key_id},
      {"key_fingerprint", device.key_fingerprint},
      {"added_at", device.added_at},
  };
  put(body, "repository", device.repository);
  put(body, "device_name", device.device_name);
  put(body, "host_user_id", device.host_user_id);
  put(body, "host_login", device.host_login);
  put(body, "request_number", device.request_number);
  put(body, "added_by", device.added_by);
  const auto plain = body.dump(2) + '\n';
  if (!encrypted(project)) return plain;
  return holder::privacy::encrypt_project_blob(project.project_id, *project.project_key_id, plain);
}

template <class T> std::optional<T> optional_field(const nlohmann::json& body, const char* key) {
  const auto found = body.find(key);
  if (found == body.end() || found->is_null()) return std::nullopt;
  return found->get<T>();
}

ProjectDevice parse(const holder::model::Project& project, const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  if (encrypted(project))
    text = holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, text);
  try {
    const auto body = nlohmann::json::parse(text);
    if (body.value("version", 0) != 1)
      throw DataCorrupted("unknown device record version: " + path_to_utf8(path));
    ProjectDevice device;
    device.deploy_key_id = body.at("deploy_key_id").get<long long>();
    device.key_fingerprint = body.at("key_fingerprint").get<std::string>();
    device.added_at = body.at("added_at").get<long long>();
    device.repository = optional_field<std::string>(body, "repository");
    device.device_name = optional_field<std::string>(body, "device_name");
    device.host_user_id = optional_field<long long>(body, "host_user_id");
    device.host_login = optional_field<std::string>(body, "host_login");
    device.request_number = optional_field<std::int32_t>(body, "request_number");
    device.added_by = optional_field<std::string>(body, "added_by");
    return device;
  } catch (const nlohmann::json::exception& error) {
    throw DataCorrupted("a device record is damaged: " + path_to_utf8(path) + ": " + error.what());
  }
}

// A recovered project commits nothing before its first pull: a commit would start a history
// unrelated to its remote's.
void require_pulled(const holder::model::Project& project) {
  if (std::filesystem::exists(
          path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath
      )) {
    throw Conflict("this project has not pulled from its remote yet, so it can't record devices");
  }
}

} // namespace

ProjectDevice record_project_device(
    holder_context& context,
    std::string project_id,
    const ProjectDevice& device
) {
  return with_contract_errors([&] {
    auto project = find(context, project_id);
    std::optional<holder::git::RealGitOps> own_git;
    auto& git = context.git != nullptr ? *context.git : own_git.emplace();
    auto operation = git.lock_operation(path_from_utf8(project.root_path));
    project = find(context, project_id);
    require_pulled(project);
    git.open_for_writing(path_from_utf8(project.root_path));
    const auto path = device_path(device.deploy_key_id);
    auto merged = device;
    // A key recorded again, say pasted after its request was approved, keeps what the earlier
    // record knew: removal needs the requester's user ID.
    const auto existing = path_from_utf8(project.root_path) / path;
    if (std::filesystem::exists(existing)) {
      const auto before = parse(project, existing);
      if (!merged.repository) merged.repository = before.repository;
      if (!merged.device_name) merged.device_name = before.device_name;
      if (!merged.host_user_id) merged.host_user_id = before.host_user_id;
      if (!merged.host_login) merged.host_login = before.host_login;
      if (!merged.request_number) merged.request_number = before.request_number;
      if (!merged.added_by) merged.added_by = before.added_by;
      merged.added_at = std::min(merged.added_at, before.added_at);
    }
    git.write_file(path, render(project, merged));
    git.stage_path(path);
    // A fixed subject: the record may be encrypted, the commit message never is.
    git.commit("Record a device");
    return merged;
  });
}

std::vector<ProjectDevice> list_project_devices(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    const auto project = find(context, project_id);
    std::vector<ProjectDevice> out;
    const auto dir = path_from_utf8(project.root_path) / kDevicesDir;
    if (!std::filesystem::is_directory(dir)) return out;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
      if (holder::privacy::left_by_the_system(path_to_utf8(entry.path().filename()))) continue;
      if (entry.is_regular_file() && entry.path().extension() == ".json")
        out.push_back(parse(project, entry.path()));
    }
    std::sort(out.begin(), out.end(), [](const ProjectDevice& a, const ProjectDevice& b) {
      return a.added_at != b.added_at ? a.added_at < b.added_at : a.deploy_key_id < b.deploy_key_id;
    });
    return out;
  });
}

void remove_project_device(
    holder_context& context,
    std::string project_id,
    long long deploy_key_id
) {
  with_contract_errors([&] {
    auto project = find(context, project_id);
    std::optional<holder::git::RealGitOps> own_git;
    auto& git = context.git != nullptr ? *context.git : own_git.emplace();
    auto operation = git.lock_operation(path_from_utf8(project.root_path));
    project = find(context, project_id);
    const auto path = device_path(deploy_key_id);
    if (!std::filesystem::exists(path_from_utf8(project.root_path) / path))
      throw NotFound("no device recorded with deploy key " + std::to_string(deploy_key_id));
    require_pulled(project);
    git.open_for_writing(path_from_utf8(project.root_path));
    holder::core::require_no_link_below(path_from_utf8(project.root_path), path);
    git.remove_path(path);
    std::filesystem::remove(path_from_utf8(project.root_path) / path);
    git.commit("Remove a device record");
  });
}

} // namespace holder::contract
