#include "home/HomeDevices.h"

#include "home/Home.h"
#include "identity/Uuid.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <tuple>
#include <utility>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr const char* kThisDevicePath = ".git/holder-this-device";
constexpr const char* kJoinedAt = "joined_at";
constexpr const char* kRemovedAt = "removed_at";
constexpr const char* kNamePath = "this-device.json";

std::string text(const json& body, const char* field) {
  const auto found = body.find(field);
  return found != body.end() && found->is_string() ? found->get<std::string>() : std::string();
}

std::optional<long long> time(const json& body, const char* field) {
  const auto found = body.find(field);
  if (found == body.end() || !found->is_number_integer()) return std::nullopt;
  return found->get<long long>();
}

// Empty before it was added or listed itself.
std::string this_device(const holder::model::Project& home) {
  const auto note = fs::path(home.root_path) / kThisDevicePath;
  return fs::exists(note) ? holder::core::RealFs().read_file(note) : std::string();
}

std::optional<ThisDevice> named(const fs::path& data_folder) {
  if (!fs::exists(data_folder / kNamePath)) return std::nullopt;
  const auto body =
      json::parse(holder::core::RealFs().read_file(data_folder / kNamePath), nullptr, false);
  if (!body.is_object()) return std::nullopt;
  return ThisDevice{text(body, "name"), text(body, "ssh_key")};
}

} // namespace

std::vector<HomeDevice> list_home_devices(const holder::model::Project& home) {
  std::vector<HomeDevice> out;
  const auto own = this_device(home);
  for (const auto& record : list_home_records(home, kDeviceRecords).records) {
    if (record.body.contains(kRemovedAt)) continue;
    out.push_back(
        {record.id,
         text(record.body, "name"),
         time(record.body, "added_at").value_or(0),
         time(record.body, kJoinedAt),
         text(record.body, "ssh_key"),
         record.id == own}
    );
  }
  std::ranges::sort(out, {}, [](const HomeDevice& device) {
    return std::tie(device.added_at, device.id);
  });
  return out;
}

void note_device_being_added(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    const std::string& name,
    long long now
) {
  put_home_record(
      git,
      home,
      kDeviceRecords,
      id,
      {{"name", name}, {"added_at", now}, {"updated_at", now}}
  );
}

void remember_this_device(const holder::model::Project& home, const std::string& id) {
  holder::core::RealFs().write_file(fs::path(home.root_path) / kThisDevicePath, id);
}

void name_this_device(const fs::path& data_folder, const ThisDevice& device) {
  const auto body = json{{"name", device.name}, {"ssh_key", device.ssh_key}}.dump();
  const holder::core::RealFs files;
  const auto path = data_folder / kNamePath;
  if (fs::exists(path) && files.read_file(path) == body) return;
  fs::create_directories(data_folder);
  files.write_file(path, body);
}

void list_this_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const fs::path& data_folder,
    long long now
) try {
  if (!home.git_remote_url) return;
  const auto device = named(data_folder);
  auto id = this_device(home);
  if (id.empty()) {
    if (!device) return;
    id = holder::identity::uuid_v4();
    remember_this_device(home, id);
  }
  const auto listed = get_home_record(home, kDeviceRecords, id);
  // There's none until the device that added this one has synced.
  if (!listed && !device) return;
  auto record = listed.value_or(json{{"added_at", now}});
  if (record.contains(kRemovedAt)) return;
  if (!record.contains(kJoinedAt)) record[kJoinedAt] = now;
  if (device) {
    record["name"] = device->name;
    if (device->ssh_key.empty())
      record.erase("ssh_key");
    else
      record["ssh_key"] = device->ssh_key;
  }
  if (record == listed) return;
  record["updated_at"] = now;
  put_home_record(git, home, kDeviceRecords, id, std::move(record));
} catch (const std::exception& error) {
  spdlog::warn("Can't list this device in Home yet: {}", error.what());
}

bool remove_home_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    long long now
) {
  if (!holder::identity::is_valid_uuid(id)) return false;
  auto operation = git.lock_operation(home.root_path);
  auto record = get_home_record(home, kDeviceRecords, id);
  if (!record || record->contains(kRemovedAt)) return false;
  if (id == this_device(home))
    throw holder::model::ConflictError("this is the device you're using");
  (*record)[kRemovedAt] = now;
  (*record)["updated_at"] = now;
  put_home_record(git, home, kDeviceRecords, id, std::move(*record));
  return true;
}

bool restore_home_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    long long now
) {
  if (!holder::identity::is_valid_uuid(id)) return false;
  auto operation = git.lock_operation(home.root_path);
  auto record = get_home_record(home, kDeviceRecords, id);
  if (!record) return false;
  if (record->erase(kRemovedAt) == 0) return true;
  (*record)["updated_at"] = now;
  put_home_record(git, home, kDeviceRecords, id, std::move(*record));
  return true;
}

} // namespace holder::home
