#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/ConflictError.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <functional>
#include <optional>
#include <string>

namespace holder::home {

// This device's Home has something that its server doesn't, so the other devices couldn't get it.
// Sync it and try again.
struct NotSentError : holder::model::ConflictError {
  NotSentError()
      : ConflictError(
            "this device's Home has something new, which has to sync before it can become part of "
            "another"
        ) {}
};

// Makes a Home that another device made, and that is here with its cards, this device's Home. The
// person asks for this: a project from somebody else could hold a mark too (home/Home.h).
//
// A device makes a Home of its own when it first starts, so there are two. The chosen one takes
// over its list of projects, and everything the person put in it (home/MergeHome.h). One nobody has
// used goes for good, its folder too. The folder of one that was used stays, with its history, but
// no project here uses it. That also goes for one whose key is gone from this device, wherever it
// synced: what can still be read of its cards moves (save_readable_into), and its folder keeps
// the rest in case the key turns up. [before_removal] is called with the project just before it
// goes, once nothing can stop it but an error. Doing it again changes nothing.
//
// If this device's own syncs, its person's other devices have it too. Call tell_other_devices first
// (home/FollowHome.h). If one of them has made it part of the chosen Home already, only what
// changed here since then is moved (home/MergeHome.h), and the chosen one should sync again after.
//
// Throws std::invalid_argument for a project that isn't a Home, and ConflictError, having changed
// nothing, for a Home that hasn't had its first sync, or when this device's own has files Holder
// doesn't know. Throws NotSentError as well, if this is the first device to move a Home that syncs.
void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const holder::model::Project&)>& before_removal,
    long long now
);

// The Home that was taking in another when Holder was stopped, if there is one. Give it to use_home
// at startup, before anything reads or syncs it: some cards are in both.
std::optional<std::string> home_to_finish(holder::platform::Db& db);

// Notes that [home] is to take in the one called [from], once it has been fetched.
void take_in_later(const holder::model::Project& home, const std::string& from);
bool is_taking_in(const holder::model::Project& home);

} // namespace holder::home
