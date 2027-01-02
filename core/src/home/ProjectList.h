#pragma once

#include "git/GitOps.h"
#include "git/KnownServers.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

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
  std::size_t unlocked = 0; // Projects whose key was missing here, and came from Home.
};

// Brings the list and this device's projects into line, without using the network. It can be
// interrupted at any point and run again. Run it at startup, when a project changes, and once Home
// has synced; not while holding a project's lock.
//
// - A project on this device gets a record. Its name and address change there only when they change
//   here: a device that is behind doesn't put old ones back.
// - A record this device has never seen becomes a project here, waiting for its first sync.
// - One the person removed from the list doesn't, on any device. A device that has it keeps it.
// - A project taken off this device stays in the list, so the other devices keep it, and doesn't
//   come back here. One lost with the database before its first sync does, in the same folder.
// - A record also has the keys this device knows for the project's SSH server, so that the person's
//   other devices trust it without asking. They are used only on a device that never had a key for
//   that server: one that did keeps its own, or goes on without. GitHub's are pinned instead.
// - A project here whose key is missing gets it from its record, as in a copy of the Holder folder,
//   which doesn't have the keyring. A key that is here is never replaced.
// - An SSH and a web address for the same repository are left alone: each device connects in its
//   own way.
// - A project this device had at another address before it had the list stays there until it syncs,
//   which finds out which address works (other_address).
//
// Does nothing without a Home, or before Home's first sync. Never throws: a project that can't be
// dealt with now waits for the next time.
ProjectListChanges settle_project_list(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    long long now
);

// Whether another of the person's devices trusts this key for the server, going by Home's list.
// Never throws.
bool trusted_on_another_device(holder::platform::Db& db, const holder::git::ServerKey& server);

// Call before a project is taken off this device, so that one still waiting for its first sync
// isn't taken for one that was lost with the database. The list stays as it is until the result is
// let go, which must be after the project is gone: settling in between would note it as waiting
// again.
[[nodiscard]] std::unique_lock<std::mutex> project_is_removed(
    holder::platform::Db& db,
    const std::string& project_id
);

// For a Home that takes another's place. The list stays as it is until this is let go.
[[nodiscard]] std::unique_lock<std::mutex> hold_project_list();
// Gives [to] the owner's choices and what [from] says about projects that aren't on this device,
// including which were taken off it. A project that both list keeps every key and address. Settling
// lists those that are here. Both belong to this device's person, and hold_project_list is held.
void carry_over_project_list(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& from,
    const holder::model::Project& to,
    long long now
);

// Another place where the project may be: two Homes listed it at different addresses, before they
// became one. Syncing the project (sync/ProjectSyncOperation.h) finds out which works.
struct OtherAddress {
  std::string here; // The one this device uses.
  std::string address;
  bool listed = false; // Home lists [address]; otherwise it's only noted there.
};
// None when Home, or this device, has only one. One that is only noted is given at most once a day,
// unless [ask_again].
std::optional<OtherAddress> other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    bool ask_again,
    long long now
);
// Each of these returns false, and does nothing, when the project isn't at the address it was
// thought to have: [other].here, or for the third the listed one.
//
// Goes to a noted address, to bring back what is there. Home's list stays as it is.
bool visit_other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
);
// Goes to the listed one. The one it had is noted.
bool use_listed_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
);
// Once what was at [listed].here is at the listed address too: that one needn't be noted any more.
bool brought_from_other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& listed,
    long long now
);
// Lists the one it has instead, so the other devices follow. The listed one, which this device
// can't find, stays noted. Does nothing when another device couldn't find the one it has.
bool list_address_here(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
);

// Read before creating a replacement checkout, so even its first metadata
// commit uses the owner's preference. Never take it from a shared backup.
std::optional<std::string> author_for_restore(
    holder::platform::Db& db,
    const std::string& project_id
);

// Called during adoption, before any cards are copied to the chosen Home.
void prepare_home_author(const holder::model::Project& chosen, const holder::model::Project* from);

// The local Git preference has been saved. Remember it privately for fresh checkouts.
void save_author_changed(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& id,
    long long now
);

// Private to the owner, including before the project has synced. Hold the list across the
// project lookup and the operation. The caller checks that a newly chosen person exists here.
struct IdentityChange {
  std::optional<std::string> expected;
  std::optional<std::string> selected;
};
std::optional<std::string> my_identity(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& project,
    long long now,
    const std::optional<IdentityChange>& change = std::nullopt
);

// What another device needs to open [project], as in the list of projects.
nlohmann::json record_for_other_devices(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const holder::model::Project& project,
    long long now
);
// Opens a project from such a record. It waits for its first sync.
holder::model::Project open_from_record(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& home,
    const std::string& id,
    const nlohmann::json& record,
    long long now
);

enum class MissingReason {
  RemovedHere, // Taken off this device, and still in the list.
  NeverSynced, // Its cards are only on the device that made it.
  NotFetched, // A project here whose first sync hasn't worked yet.
  CannotOpen, // Listed, but this device couldn't make it from its record.
};

struct MissingProject {
  std::string project_id;
  std::optional<std::string> name; // None when its record can't be read.
  MissingReason reason = MissingReason::CannotOpen;
  bool can_be_opened = false; // Whether open_missing_project has what it needs.
  std::optional<std::string> error; // What went wrong the last time, when something did.
};

// Folders outside the usual place that a project had before it was taken off this device.
using KeptFolders =
    std::function<std::vector<std::filesystem::path>(const std::string& project_id)>;

// The person's projects whose cards aren't on this device, by name; or, if [removed], those they
// removed from their list instead. Reads only. Throws a PrivacyError when Home's key can't be used:
// every record would look damaged.
std::vector<MissingProject> missing_projects(
    holder::platform::Db& db,
    const KeptFolders& kept_folders,
    bool removed = false
);

// Opens a listed project here, also one that was taken off this device. It comes back in the folder
// it had, with its cards, if that is still there; otherwise it waits for its first sync. None
// when it isn't listed. One the person had removed is in their list again. Throws ConflictError for
// one that is here already or that only another device has.
std::optional<holder::model::Project> open_missing_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const KeptFolders& kept_folders,
    long long now
);

// Removes a project that isn't on this device from the person's list, on all their devices. Its
// record stays, with its key, so open_missing_project can still bring it back. None when it isn't
// listed. Throws ConflictError for one that is here, or whose record can't be read.
std::optional<MissingProject> remove_missing_project(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const KeptFolders& kept_folders,
    long long now
);

} // namespace holder::home
