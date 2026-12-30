#pragma once

#include "git/GitOps.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <string>
#include <vector>

// Two Homes become one: everything in one of them moves into the other.
namespace holder::home {

// Homes whose keys this one still needs, one private record each. A file kept in outside storage
// stays locked with the key of the project it was added to, however often its record moves.
// The key itself is missing if it was gone when that Home was replaced.
inline constexpr const char* kKeyRecords = "keys";

// Puts a copy of everything the person has in [from] into [to], locked with [to]'s own key, and
// commits it. The list of projects is not included (home/ProjectList.h). Returns the paths it added
// to [to]; [from] stays as it is. Doing it again brings the copies up to date.
//
// IDs stay the same, so links keep working. The exceptions are IDs made from the project's own:
// those of text read from attachments, its translations, and notes that one was deleted.
//
// Throws ConflictError, having changed nothing, when [from] has a file this version of Holder
// doesn't know. Hold both projects' locks.
std::vector<std::string> copy_home_into(
    holder::git::GitOps& git,
    const holder::model::Project& from,
    const holder::model::Project& to,
    const std::vector<std::string>& left_out,
    long long now
);

// The same for a [from] whose key is gone, so that its files can't be read. This device's database
// has a readable copy of most of what they say: cards, with their text as search knows it,
// conversations, people, and what is known about attachments. The attachments themselves stay
// locked unless the key turns up. Cards in the Trash, and any others search doesn't have, stay
// behind. What [to] has already is left alone.
//
// If other devices may still have [from], everything but people gets a new ID: a device can't have
// two projects with the same card. Its attachments then only open in [from] itself.
std::vector<std::string> save_readable_into(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& from,
    const holder::model::Project& to,
    long long now
);

// Takes out what that left in [to] under new IDs, for a switch that was stopped before the key of
// [from] turned up again: [from] stays then, so its cards shouldn't be in both. False if there was
// nothing.
bool undo_saving(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::model::Project& from,
    const holder::model::Project& to
);

// Takes those copies out of [to] again.
void remove_copies(
    holder::git::GitOps& git,
    const holder::model::Project& to,
    const std::vector<std::string>& paths
);

// Makes the links other projects on this device have to cards in [from] lead to [to]. Not while
// holding a project's lock. Never throws for a card it can't change: that link stays as it was.
void point_links_at(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& from,
    const holder::model::Project& to
);

// Gives this device's keyring the keys Home remembers. Never throws for one it can't use.
void settle_home_keys(const holder::model::Project& home);

// Whether [home] is a Home that remembers the key of [project_id].
bool home_remembers_key(const holder::model::Project& home, const std::string& project_id);

} // namespace holder::home
