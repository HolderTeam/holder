#include "git/GitLocks.h"

#include "model/GitLockedError.h"

#include <git2.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <optional>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace holder::git {
namespace {

using Locks = std::map<fs::path, fs::file_time_type>;

fs::path from_git(const char* path) {
  const std::string_view utf8(path);
  return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string to_utf8(const fs::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

// The time a lock file last changed, or nothing if there's no such file.
std::optional<fs::file_time_type> lock_time(const fs::path& path) {
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(path, ec))) return std::nullopt;
  const auto time = fs::last_write_time(path, ec);
  if (ec) return std::nullopt; // LCOV_EXCL_LINE - it went between the two calls
  return time;
}

// Whether anything at all is at [path]. Git only makes files there, but whatever it is stops it.
bool blocked(const fs::path& path) {
  std::error_code ec;
  return fs::exists(fs::symlink_status(path, ec));
}

// What stops Holder's writes: whatever is where the locks go for the index, HEAD, the config,
// packed refs and every ref. A ref's name can't end in ".lock", so under refs/ that ending is
// always a lock.
std::vector<fs::path> find_blocks(git_repository* repo) {
  std::vector<fs::path> found;
  const auto add = [&](const fs::path& path) {
    if (blocked(path)) found.push_back(path);
  };
  // These differ only in a linked worktree, which keeps its own index and HEAD.
  const auto own = from_git(git_repository_path(repo));
  const auto shared = from_git(git_repository_commondir(repo));
  add(own / "index.lock");
  add(own / "HEAD.lock");
  add(shared / "config.lock");
  add(shared / "packed-refs.lock");
  std::error_code ec;
  for (fs::recursive_directory_iterator it(shared / "refs", ec), end; !ec && it != end;
       it.increment(ec)) {
    if (it->path().extension() == ".lock") add(it->path());
  }
  return found;
}

// The lock files among them, with when each last changed.
Locks find_locks(git_repository* repo) {
  Locks found;
  for (const auto& path : find_blocks(repo))
    if (const auto time = lock_time(path)) found.emplace(path, *time);
  return found;
}

std::mutex& opened_mutex() {
  static std::mutex mutex;
  return mutex;
}

// By Git directory: the locks that were there when this process first opened it and are still
// candidates for clearing.
std::map<fs::path, Locks>& opened() {
  static std::map<fs::path, Locks> map;
  return map;
}

} // namespace

void clear_leftover_locks(git_repository* repo, fs::file_time_type now) {
  const std::lock_guard guard(opened_mutex());
  const auto [entry, first_open] = opened().try_emplace(from_git(git_repository_path(repo)));
  auto& candidates = entry->second;
  if (first_open) candidates = find_locks(repo);
  std::erase_if(candidates, [&](const auto& candidate) {
    const auto& [path, seen] = candidate;
    // Gone, or changed since: whatever is there now belongs to a running program.
    if (lock_time(path) != seen) return true;
    if (now - seen < LEFTOVER_LOCK_AGE) return false;
    std::error_code ec;
    fs::remove(path, ec);
    if (ec) {
      spdlog::warn("Couldn't clear a leftover Git lock: {}", ec.message()); // LCOV_EXCL_LINE
      return false; // LCOV_EXCL_LINE
    }
    spdlog::warn("Cleared a leftover Git lock: {}", to_utf8(path.filename()));
    return true;
  });
}

void require_unlocked(git_repository* repo) {
  const auto refuse_if_locked = [](const fs::path& path) {
    if (blocked(path)) throw holder::model::GitLockedError(to_utf8(path.filename()) + " exists");
  };
  refuse_if_locked(from_git(git_repository_path(repo)) / "index.lock");
  git_reference* head = nullptr;
  if (git_reference_lookup(&head, repo, "HEAD") != 0) return;
  if (const char* branch = git_reference_symbolic_target(head)) {
    auto lock = from_git(git_repository_commondir(repo)) / from_git(branch);
    lock += ".lock";
    git_reference_free(head);
    refuse_if_locked(lock);
    return;
  }
  git_reference_free(head);
  refuse_if_locked(from_git(git_repository_path(repo)) / "HEAD.lock");
}

std::vector<std::string> clear_all_locks(git_repository* repo) {
  const auto shared = from_git(git_repository_commondir(repo));
  std::vector<std::string> removed;
  for (const auto& path : find_blocks(repo)) {
    std::error_code ec;
    const bool existed = fs::remove(path, ec);
    if (ec) throw holder::model::GitLockedError(to_utf8(path.filename()) + ": " + ec.message());
    if (existed) removed.push_back(to_utf8(path.lexically_relative(shared)));
  }
  return removed;
}

} // namespace holder::git
