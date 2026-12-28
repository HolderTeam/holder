#pragma once

#include "git/GitOps.h"
#include "platform/Db.h"

#include <cstddef>
#include <string>

// Home's list of its person's projects: one private record each, with the project's name, address
// and key, so that a device that can open Home can open everything else.
namespace holder::home {

inline constexpr const char* kProjectRecords = "projects";
// What this device last saw in the list. It tells a change made here from one made on another
// device, and a project taken off this device from one it never had. It never leaves the device.
inline constexpr const char* kSeenProjectsPath = ".git/holder-home-projects.json";

struct ProjectListChanges {
  std::size_t recorded = 0; // Records in Home added or changed.
  std::size_t opened = 0; // Projects this device didn't have. The next sync fetches their cards.
  std::size_t moved = 0; // Projects that follow another device to a new address.
};

// Brings the list and this device's projects into line, without using the network. It can be
// interrupted at any point and run again. Run it at startup, when a project changes, and once Home
// has synced; not while holding a project's lock.
//
// - A project on this device gets a record. Its name and address change there only when they change
//   here: a device that is behind doesn't put old ones back.
// - A record this device has never seen becomes a project here, waiting for its first sync.
// - A project taken off this device stays in the list, so the other devices keep it, and doesn't
//   come back here. One lost with the database before its first sync does, in the same folder.
// - An SSH and a web address for the same repository are left alone: each device connects in its
//   own way.
//
// Does nothing without a Home, or before Home's first sync. Never throws: a project that can't be
// dealt with now waits for the next time.
ProjectListChanges settle_project_list(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    long long now
);

// Call before a project is taken off this device, so that one still waiting for its first sync
// isn't taken for one that was lost with the database. Never throws.
void project_is_removed(holder::platform::Db& db, const std::string& project_id);

} // namespace holder::home
