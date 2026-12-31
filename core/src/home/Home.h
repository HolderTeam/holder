#pragma once

#include "git/GitOps.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

// Home: the one project that is private to a person. Two things say which project that is:
//
// - The mark, .holder/home/home.json, is part of the project, so it syncs and outlasts renames and
//   database rebuilds. It is encrypted, like everything in Home. A project that has it is never
//   shared. It only counts if the project's own key opens it and it names the project, so nobody
//   can stop an ordinary project being shared by adding a file.
// - This device's own note, .git/holder-home, never leaves the device. Only a project with it is
//   this device's Home, and only that one may be given anything private. The mark isn't enough:
//   anyone who shares a project could put one in it, to be given what Home holds.
namespace holder::home {

inline constexpr const char* kHomeDir = ".holder/home";
inline constexpr const char* kHomeMarkPath = ".holder/home/home.json";
inline constexpr const char* kThisDevicesHomePath = ".git/holder-home";

// Whether a project path holds something private to Home.
bool is_home_path(const std::string& relative_path);

// Whether this is the Home of this device.
bool is_home(const holder::model::Project& project);

// Whether this is a Home: this device's, or one another device made.
bool is_any_home(const holder::model::Project& project);

// Whether a project here is a Home that some device made: its own key opens the mark. Never true
// without its key.
bool is_marked_home(const holder::model::Project& project);

// Makes an encrypted project this device's Home: commits the mark, then leaves the device's note.
void make_home(holder::git::GitOps& git, const holder::model::Project& project);

// The encrypted mark also holds preferences that belong to Home itself.
nlohmann::json home_mark(const holder::model::Project& home);
void update_home_mark(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    nlohmann::json body
);

// Run at startup, on a device that has projects. An existing Home gets the mark if it lost it. A
// device from before there was a mark gives it to the project called "Home", but only one that is
// encrypted and that nobody else can have: never synced, no other devices, not opened from a file.
// Otherwise it is an ordinary project, and the device goes without a Home. Never throws for a
// project that can't be changed now; the next start tries again.
void settle_home(holder::platform::Db& db, holder::git::GitOps& git);

// In a Home: the one it became part of, by ID, as in the list of projects. The other devices that
// have it follow (home/FollowHome.h).
inline constexpr const char* kMovedRecords = "moved";
// In the Home that was kept: those it took in from a server, and which commit of each.
inline constexpr const char* kTakenInRecords = "taken-in";

struct HomeRecord {
  std::string id;
  nlohmann::json body;
};

struct HomeRecords {
  std::vector<HomeRecord> records; // By ID.
  // The IDs of those that can't be read, so that nobody takes them for missing.
  std::vector<std::string> unreadable;
};

// Home's private records, one encrypted file each: .holder/home/<kind>/<id>.json. Records changed
// on two devices merge like other files (sync/ProjectFileMerge.h), so [body] is an object that
// keeps the fields it doesn't know, with an "updated_at". Both names are visible on a Git server;
// the text isn't. They are lowercase letters, digits and hyphens.
HomeRecords list_home_records(const holder::model::Project& home, const std::string& kind);
// None only if absent. A damaged record must never be mistaken for a new one.
std::optional<nlohmann::json> get_home_record(
    const holder::model::Project& home,
    const std::string& kind,
    const std::string& id
);
// Only for this device's Home, once it has pulled. Commits, unless nothing changes.
void put_home_record(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& kind,
    const std::string& id,
    nlohmann::json body
);
// False when there was none.
bool remove_home_record(
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& kind,
    const std::string& id
);

} // namespace holder::home
