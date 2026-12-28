#pragma once

#include "git/GitOps.h"
#include "model/Project.h"
#include "model/ProjectSyncState.h"

namespace holder::sync {

// Called straight after GitRepo::merge_remote_taking_theirs_for_conflicts, which keeps the other
// device's version of every file both devices changed. Brings back what this device changed in the
// files that aren't cards:
// - Project settings, resources, storage locations, AI threads and device records are combined
//   field by field (see merge_records).
// - Identities retain competing names as claims. A preference clash reports the other claim ID.
//   Claims are indivisible, and withdrawing the same assertion on either device withdraws it.
// - A file one device removed while the other edited it is kept, edited.
// - A location or AI thread one device removed stays when the other device started using it;
//   without it the project can't be indexed.
// - What can't be combined keeps the other device's version, and is added to changes.
// Saved in commits of its own, so history can undo it. When recovering, the other device's project
// settings stand: this device's were made up before it had seen them.
void merge_project_files(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const holder::git::NonFastForwardPullError& diverged,
    const holder::git::GitRepo::DivergedMergeResult& merged,
    bool recovering,
    holder::model::PullChanges* changes
);

} // namespace holder::sync
