#include "sync/IndexFreshness.h"

#include "git/RepoSyncMetrics.h"
#include "platform/PathText.h"
#include "project/ProjectManifest.h"

#include <git2.h>

#include <array>
#include <filesystem>
#include <map>
#include <mutex>
#include <tuple>

namespace holder::sync {
namespace {

constexpr long long kSameCommitSeconds = 600;
constexpr long long kChangedSeconds = 60;

using Key = std::tuple<std::filesystem::path, std::string, std::string>;

struct Rebuilt {
  std::optional<std::string> commit;
  long long at = 0;
};

std::mutex& rebuilt_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<Key, Rebuilt>& rebuilt() {
  static std::map<Key, Rebuilt> all;
  return all;
}

Key key_of(const holder::platform::Db& db, const holder::model::Project& project) {
  return {db.path(), project.project_id, project.root_path};
}

} // namespace

std::optional<std::string> checked_out_commit(const holder::model::Project& project) {
  git_libgit2_init();
  std::optional<std::string> commit;
  git_repository* repo = nullptr;
  git_oid oid{};
  if (git_repository_open(&repo, project.root_path.c_str()) == 0 &&
      git_reference_name_to_id(&oid, repo, "HEAD") == 0) {
    std::array<char, GIT_OID_HEXSZ + 1> hex{};
    commit = git_oid_tostr(hex.data(), hex.size(), &oid);
  }
  git_repository_free(repo);
  git_libgit2_shutdown();
  return commit;
}

bool index_is_fresh(
    const holder::platform::Db& db,
    const holder::model::Project& project,
    const std::optional<std::string>& before,
    long long now
) {
  const auto commit = checked_out_commit(project);
  if (!commit || commit != before) return false;
  long long age = 0;
  bool same = false;
  {
    const std::lock_guard lock(rebuilt_mutex());
    const auto known = rebuilt().find(key_of(db, project));
    if (known == rebuilt().end()) return false;
    age = now - known->second.at;
    same = known->second.commit == commit;
  }
  // A clock that was put back says nothing.
  if (age < 0 || age >= (same ? kSameCommitSeconds : kChangedSeconds)) return false;
  const std::filesystem::path root(path_from_utf8(project.root_path));
  if (std::filesystem::exists(root / holder::project::kPendingRecoveryPath) ||
      holder::project::is_unread(path_from_utf8(project.root_path))) {
    return false;
  }
  return age < kChangedSeconds ||
         holder::git::inspect_repo_sync_metrics(root, "origin").uncommitted_changes_count == 0;
}

void note_index_rebuilt(
    const holder::platform::Db& db,
    const holder::model::Project& project,
    long long now
) {
  // One in memory can't be told from another.
  if (db.path().empty() || db.path() == ":memory:") return;
  auto commit = checked_out_commit(project);
  const std::lock_guard lock(rebuilt_mutex());
  rebuilt()[key_of(db, project)] = {std::move(commit), now};
}

void forget_index_rebuilt(const holder::platform::Db& db, const holder::model::Project& project) {
  const std::lock_guard lock(rebuilt_mutex());
  rebuilt().erase(key_of(db, project));
}

} // namespace holder::sync
