#pragma once

#include "git/GitRepo.h"
#include "git/RemoteGit.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>

namespace holder::git {

struct GitHelperSettings {
  // The holderd to start. This one when empty.
  std::filesystem::path program = {};
  // Whether Holder is closing.
  std::function<bool()> stopping = [] {
    return false;
  };
  // How long without progress means that the helper is stuck. Longer than libgit2's own limit,
  // which ends most waits itself and leaves nothing to clear up.
  std::chrono::milliseconds stuck_after = kGitStallLimit + std::chrono::seconds(30);
  // How long operations may go on once Holder is closing, all together: most need less.
  std::chrono::milliseconds closing_grace = std::chrono::seconds(2);
};

// Does each operation in a process of its own (GitHelper.h), and ends it when it's stuck or Holder
// is closing. The calling thread waits. Whatever happens to the helper, this returns or throws.
std::shared_ptr<RemoteGit> helper_remote_git(GitHelperSettings settings);

} // namespace holder::git
