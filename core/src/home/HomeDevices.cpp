#include "home/HomeDevices.h"

#include "home/Home.h"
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

} // namespace

std::vector<HomeDevice> list_home_devices(const holder::model::Project& home) {
  std::vector<HomeDevice> out;
  for (const auto& record : list_home_records(home, kDeviceRecords).records) {
    HomeDevice device{record.id, {}, 0, std::nullopt};
    if (const auto name = record.body.find("name"); name != record.body.end() && name->is_string())
      device.name = name->get<std::string>();
    if (const auto at = record.body.find("added_at");
        at != record.body.end() && at->is_number_integer())
      device.added_at = at->get<long long>();
    if (const auto at = record.body.find("joined_at");
        at != record.body.end() && at->is_number_integer())
      device.joined_at = at->get<long long>();
    out.push_back(std::move(device));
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

void note_this_device_joined(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    long long now
) try {
  const auto note = fs::path(home.root_path) / kThisDevicePath;
  if (!fs::exists(note)) return;
  const auto id = holder::core::RealFs().read_file(note);
  auto record = get_home_record(home, kDeviceRecords, id);
  // There's no record until the other device has synced, or once somebody took this one off.
  if (!record || record->contains("joined_at")) return;
  (*record)["joined_at"] = now;
  (*record)["updated_at"] = now;
  put_home_record(git, home, kDeviceRecords, id, std::move(*record));
} catch (const std::exception& error) {
  spdlog::warn("Can't note yet that this device uses Home: {}", error.what());
}

} // namespace holder::home
