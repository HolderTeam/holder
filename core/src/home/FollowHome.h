#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <filesystem>
#include <optional>
#include <string>

// A Home that syncs can become part of another (home/UseHome.h). Its person's other devices have it
// too, and follow by themselves: the Home that went says where, in a private record of its own.
// Each device then moves what it has, so nothing written on one that was away is lost.
namespace holder::home {

// Before use_home, for a chosen Home that is here with its cards. If this device's own Home syncs,
// syncs both, so that nothing on the server is missed, then leaves the record for the other devices
// and sends it. Uses the network; not while holding a lock. Does nothing if use_home has begun.
//
// Throws ConflictError, having moved nothing, when this device's Home can't be moved or has gone to
// a third one. Any other failure to sync is a std::runtime_error, and can be tried again. Once the
// record has left, the merge happens in any case: if use_home fails now, this device follows like
// the others. Returns whether it told them. Then the chosen Home has to be sent as soon as it has
// taken this one in: a device that hears of it before that does all of the merging itself.
bool tell_other_devices(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& chosen_id,
    long long now
);

// Sends what was saved in this device's own Home since it synced (NotSentYet). For use_home's
// [send], as it needs no lock that use_home holds. If it can't be sent, NotSentYet comes again.
void push_own_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    long long now
);

// The same with a pull first. Not while holding a lock.
void sync_own_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    long long now
);

// After this device's Home has synced. If another device made it part of another Home, that one is
// opened here, and noted as taking this one in. Its next sync fetches it, and use_home finishes.
// Never throws: it is tried again after the next sync.
void follow_home(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& home,
    long long now
);

// After this device's Home was fetched, before it is read. Another device may have made a Home part
// of it that is open here too, as a project of its own. It is then noted as taking that one in.
void take_in_what_is_here(holder::platform::Db& db, const holder::model::Project& home);

// Whether this device's own Home says that it becomes part of [project_id]. Other devices may have
// read that, so it can't be taken back. Hold own Home's lock while the answer matters.
bool is_moving_to(holder::platform::Db& db, const std::string& project_id);
// Whether [project] has a Home's mark, or was opened here as one that hasn't been fetched yet. Only
// says what its files look like, without any key.
bool looks_like_home(const holder::model::Project& project);

// The folder of this device's own Home, if it has one.
std::optional<std::filesystem::path> own_home_folder(holder::platform::Db& db);

// Whether [project] is a Home that has cards of this device's own one, which hasn't become part of
// it here yet. Its cards can't be read into the database until then.
bool shares_cards_with_own_home(holder::platform::Db& db, const holder::model::Project& project);

// Whether [project] is a Home that this device's own one has cards of, from a backup. They can't be
// read into the database either, until the person makes it this device's Home.
bool has_cards_restored_here(holder::platform::Db& db, const holder::model::Project& project);

// Whether either is so, for a database that is still being made. [own] is this device's own Home.
bool waits_for_own_home(const holder::model::Project& project, const holder::model::Project& own);

} // namespace holder::home
