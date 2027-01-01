#pragma once

#include "git/GitOps.h"
#include "model/Project.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// The devices that use a person's Home, in its private records. Each lists itself. Taking one off
// the list can't take back what it has, or lock it out.
namespace holder::home {

inline constexpr const char* kDeviceRecords = "devices";

struct HomeDevice {
  std::string id;
  std::string name; // What it called itself. It can be empty.
  long long added_at = 0;
  // When it first had Home's cards. Nothing for one that never finished, which can still have
  // Home's key.
  std::optional<long long> joined_at;
  // The fingerprint of its own SSH key, which its person blocks on the Git server. It can be empty.
  std::string ssh_key;
  bool this_device = false;
};

// Oldest first, without those taken off the list. Throws a PrivacyError when Home's key can't be
// used.
std::vector<HomeDevice> list_home_devices(const holder::model::Project& home);

// Before the device gets the key, so that none can have it and not be listed. [id] is a new UUID.
void note_device_being_added(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    const std::string& name,
    long long now
);

// On the device that was added: which of them it is, in Home's folder. It never leaves the device.
void remember_this_device(const holder::model::Project& home, const std::string& id);

// What this device calls itself, from the app. Kept in [data_folder], which never leaves it.
struct ThisDevice {
  std::string name;
  std::string ssh_key;
  bool operator==(const ThisDevice&) const = default;
};
void name_this_device(const std::filesystem::path& data_folder, const ThisDevice& device);
// Empty for one that was never named.
std::string name_of_this_device(const std::filesystem::path& data_folder);

// Lists this device in a Home that syncs, by the name in [data_folder], and notes that it has
// joined. Nothing for one that was taken off the list, or that is listed as it is. One that was
// never named is only noted if another device added it. Never throws: it can wait for the next
// time.
void list_this_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::filesystem::path& data_folder,
    long long now
);

// Takes one off the list, on every device. It stays in the records, or it would list itself again.
// False when it isn't on the list. Throws ConflictError for this device.
bool remove_home_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    long long now
);
// Puts one back that was taken off. False when there's no such device.
bool restore_home_device(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    long long now
);

} // namespace holder::home
