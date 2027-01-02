#pragma once

#include "git/GitOps.h"
#include "model/ConflictError.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <optional>
#include <stdexcept>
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
// Cards that were restored into [from] from a backup of [to] are like those of a device that was
// away: only what was new in the backup, or has changed since, is brought, and put where the backup
// was made. [to] may have to go back there, as for copy_changes_into, so its next pull settles the
// rest. Their commit has to be in its history. Without that, a card that differs from every version
// [to] had comes as another card. One deleted for good since it was restored is left alone.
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

// The commit of [from] that [to] has taken in, if it has. None unless [from] syncs: nobody else has
// one that doesn't.
std::optional<std::string> commit_taken_in(
    const holder::model::Project& from,
    const holder::model::Project& to
);

// For a [to] that has taken [from] in already, on another device: brings only what changed in
// [from] since the commit that was taken in.
//
// A file that also changed in [to] since then has two versions to settle, which is what a pull is
// for. So [to] goes back to when it took [from] in, gets the changes there, and is left as if this
// device had been away since: its next pull brings the rest, and settles the two. [to] must have
// nothing its server doesn't have. Doing it again after it was stopped carries on, until
// forget_copying.
//
// Throws ConflictError, having changed nothing, when it can't.
std::vector<std::string> copy_changes_into(
    holder::git::GitOps& git,
    const holder::model::Project& from,
    const holder::model::Project& to,
    const std::string& taken_in,
    long long now
);

void forget_copying(const holder::model::Project& to);
// Whether it was stopped. [to] mustn't pull until it is done: the rest of the copies would replace
// what a pull had settled.
bool is_copying(const holder::model::Project& to);

// Throws ConflictError if [home] has a file that copy_home_into can't move.
void check_can_be_moved(const holder::model::Project& home);

// This device's Home has something its server doesn't. Its other devices could never get that once
// the Home has gone from here, and they need it to tell what they changed themselves.
class NotSentYet : public std::runtime_error {
 public:
  NotSentYet()
      : std::runtime_error("this device's Home has something new, so it has to sync once more first"
        ) {}
};

// Throws ConflictError if [home] has something of the person's that isn't in Git, which no other
// device could get.
void check_is_saved(const holder::model::Project& home);

// The same, and throws NotSentYet unless the server has all of [home]. Hold its lock.
void check_is_sent(const holder::model::Project& home);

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

// Gives this device's keyring the keys Home remembers. One that is there is never replaced. Never
// throws for one it can't use. Another project can remember keys too, but only its own, that it had
// while it was restored from a backup (home/RestoredProject.h): others may write in it.
void settle_home_keys(const holder::model::Project& home);

// Whether [home] remembers the key that [old] has.
bool home_remembers_key(const holder::model::Project& home, const holder::model::Project& old);

} // namespace holder::home
