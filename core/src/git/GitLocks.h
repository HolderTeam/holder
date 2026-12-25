#pragma once

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

struct git_repository;

namespace holder::git {

// How long a lock must have gone unchanged before Holder clears it without being asked. `git
// commit` keeps its lock while the message is written, so that is long, except on Android, where
// only Holder uses its projects.
#ifdef __ANDROID__
inline constexpr std::chrono::minutes LEFTOVER_LOCK_AGE{5};
#else
inline constexpr std::chrono::minutes LEFTOVER_LOCK_AGE{60};
#endif

// Git marks what it is changing with lock files, and a program that is killed leaves them behind,
// which stops every later write. Clears those that were already there when this process first
// opened the repository and haven't changed for LEFTOVER_LOCK_AGE. Any other lock may be in use,
// so it stays. Called whenever a repository is opened; never throws for a lock it can't clear.
void clear_leftover_locks(
    git_repository* repo,
    std::filesystem::file_time_type now = std::filesystem::file_time_type::clock::now()
);

// Throws GitLockedError if a lock would stop a commit to the current branch, or to HEAD itself when
// no branch is checked out, or anything else is in its place. Checked before a change writes any
// file, so a locked project isn't left with a change that was saved but never committed.
void require_unlocked(git_repository* repo);

// Removes every lock file in the repository, because someone asked for it, and any empty folder in
// a lock's place. Returns their names, relative to the Git directory; throws GitLockedError if one
// can't be removed, such as a folder with something in it.
std::vector<std::string> clear_all_locks(git_repository* repo);

} // namespace holder::git
