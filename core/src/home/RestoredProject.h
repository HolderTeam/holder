#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

// A project that was restored from a backup before this device knew where the real one is. It has
// the same ID, but a history and a key of its own. Once Home lists the real one, it becomes that:
// the real history is fetched, and what is new in the restored cards is put where the backup was
// made (home/MergeHome.h), as if this device had been away since then.
namespace holder::home {

// Notes that [project] is to become [real], which has its address and its key. The next sync does
// it. Until then the project is used as it is.
void become_later(const holder::model::Project& project, const holder::model::Project& real);
// Whether that is still to be done. Nothing may be sent before it is.
bool is_to_become_real(const holder::model::Project& project);

// Does it, for what was just fetched. The project has a new key and history afterwards, so read it
// again; the next pull settles what changed in both. Stopped at any point, it is undone or finished
// the next time. What this device had stays in its Git folder, as refs/holder/restored. Hold the
// project's lock.
//
// Throws, having changed nothing, when the real project can't be had from there.
void become_real(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const holder::model::Project& project,
    long long now
);

} // namespace holder::home
