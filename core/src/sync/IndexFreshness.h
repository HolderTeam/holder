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
// True when the pull brought nothing, no file waits to be committed, and the index was rebuilt
// for this very commit in the last 10 minutes, or for an earlier one in the last minute: that one
// this device's own changes have usually moved, and they update the index themselves. Another
// program may have, so it isn't left for longer.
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
