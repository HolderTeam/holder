#pragma once

#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"

#include <git2.h>

#include <filesystem>

namespace holder::git {

// An untracked file such as .DS_Store, or one Holder was stopped while writing. Holder never
// commits these, so there is nothing to lose and nothing to send.
inline bool is_untracked_leftover(const git_status_entry& entry) {
  return entry.status == GIT_STATUS_WT_NEW &&
         holder::privacy::never_committed(
             path_to_utf8(path_from_utf8(entry.index_to_workdir->new_file.path).filename())
         );
}

} // namespace holder::git
