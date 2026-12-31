#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <functional>
#include <optional>
#include <string>

namespace holder::home {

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
// If none has, and something was saved here after the last sync, that throws NotSentYet
// (home/MergeHome.h), unless [send] sends it then (push_own_home). That is called with the locks
// held, so whoever is writing in that Home waits: otherwise there could always be something newer.
//
// Throws std::invalid_argument for a project that isn't a Home, and ConflictError, having changed
// nothing, for a Home that hasn't had its first sync, or when this device's own has files Holder
// doesn't know.
void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const holder::model::Project&)>& before_removal,
    long long now,
    const std::function<void()>& send = {}
);

// Whether this device's Home syncs somewhere, so use_home would refuse to replace it. Not one whose
// key is gone.
bool home_stays(holder::platform::Db& db);

// In a project that this device joined as its person's Home, until use_home has made it so. It
// never leaves the device. It holds kKeyCameAlong if the key came with the code for joining it.
inline constexpr const char* kJoinedHomePath = ".git/holder-joined-home";
inline constexpr const char* kKeyCameAlong = "key";

// Whether the project's key came with the code for joining it, and it isn't this device's Home yet.
// A code can come from anybody, and bring any key. So that one goes when the project is deleted, or
// it would keep the real key out. A new code brings the real one back.
bool key_came_along(const holder::model::Project& project);
// The same, when the key hasn't opened anything either. Then another code can replace it.
bool key_is_unproven(const holder::model::Project& project);

// Whether this device has anything of the person's own: other projects, or a Home that was used.
bool has_own_content(holder::platform::Db& db);

// What Holder was stopped in the middle of, if anything: a Home that was taking in another, or one
// this device joined, once it has its cards. Give it to use_home at startup, before anything reads
// or syncs it: some cards can be in both.
std::optional<std::string> home_to_finish(holder::platform::Db& db);

// Notes that [home] is to take in the one called [from], once it has been fetched.
void take_in_later(const holder::model::Project& home, const std::string& from);
bool is_taking_in(const holder::model::Project& home);

} // namespace holder::home
