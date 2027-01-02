#pragma once

#include "model/Project.h"
#include "platform/Db.h"

#include <optional>
#include <string>

namespace holder::sync {

// Whether the index can be left as it is after a pull, for syncs that come round by themselves:
// rebuilding a large project takes seconds, in which its cards open slowly. Kept in memory, so the
// first pull after a start always rebuilds. Under the project's lock.

// [before]: the project's commit before the pull.
// True when the pull brought nothing and the index was rebuilt in the last 10 minutes, or in the
// last minute if there has been a commit since or a file waits to be committed. Those are usually
// this device's own changes, which update the index themselves, or a file that isn't a card. But
// another program may have changed a card, so it isn't left for longer.
bool index_is_fresh(
    const holder::platform::Db& db,
    const holder::model::Project& project,
    const std::optional<std::string>& before,
    long long now
);

// The index was just rebuilt from the project's files, or is about to be.
void note_index_rebuilt(
    const holder::platform::Db& db,
    const holder::model::Project& project,
    long long now
);
void forget_index_rebuilt(const holder::platform::Db& db, const holder::model::Project& project);

// The commit that is checked out, if any.
std::optional<std::string> checked_out_commit(const holder::model::Project& project);

} // namespace holder::sync
