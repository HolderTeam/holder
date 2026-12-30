#pragma once

#include "git/GitOps.h"
#include "model/Project.h"

#include <optional>
#include <string>
#include <vector>

// The devices a person gave Home's key to, in Home's private records. Taking one off the list can't
// take back what it has.
namespace holder::home {

inline constexpr const char* kDeviceRecords = "devices";

struct HomeDevice {
  std::string id;
  std::string name; // What it called itself. It can be empty.
  long long added_at = 0;
  // When it first had Home's cards. Nothing for one that never finished, which can still have
  // Home's key.
  std::optional<long long> joined_at;
};

// Oldest first. Throws a PrivacyError when Home's key can't be used.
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
// Notes that this device has joined, once it uses Home. Nothing for one that wasn't added, or that
// has noted it. Never throws: it can wait for the next time.
void note_this_device_joined(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    long long now
);

} // namespace holder::home
