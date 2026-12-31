#include "git/RepoLocks.h"

#include <map>
#include <system_error>
#include <utility>

namespace holder::git {
namespace {

std::mutex& registry_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<std::filesystem::path, std::weak_ptr<std::recursive_mutex>>& registry() {
  static std::map<std::filesystem::path, std::weak_ptr<std::recursive_mutex>> map;
  return map;
}

std::map<std::filesystem::path, std::weak_ptr<std::mutex>>& sync_registry() {
  static std::map<std::filesystem::path, std::weak_ptr<std::mutex>> map;
  return map;
}

} // namespace

GitOperationGuard::GitOperationGuard(
    std::recursive_mutex& git_ops_mutex,
    const std::filesystem::path& repo_root
)
    : repo_mutex_(repo_mutex_for(repo_root)),
      repo_lock_(*repo_mutex_),
      git_ops_lock_(git_ops_mutex) {}

std::filesystem::path canonical_repo_key(const std::filesystem::path& repo_root) {
  if (repo_root.empty()) {
    return {};
  }
  std::error_code ec;
  auto canonical = std::filesystem::weakly_canonical(repo_root, ec);
  if (ec || canonical.empty()) {
    return repo_root.lexically_normal();
  }
  return canonical;
}

std::shared_ptr<std::recursive_mutex> repo_mutex_for(const std::filesystem::path& repo_root) {
  const auto key = canonical_repo_key(repo_root);

  std::lock_guard<std::mutex> guard(registry_mutex());
  auto& slot = registry()[key];
  if (auto existing = slot.lock()) {
    return existing;
  }
  auto created = std::make_shared<std::recursive_mutex>();
  slot = created;
  return created;
}

TwoRepoLocks::TwoRepoLocks(const std::filesystem::path& one, const std::filesystem::path& other) {
  auto first = canonical_repo_key(one);
  auto second = canonical_repo_key(other);
  if (second < first) std::swap(first, second);
  first_ = repo_mutex_for(first);
  second_ = repo_mutex_for(second);
  first_lock_ = std::unique_lock(*first_);
  second_lock_ = std::unique_lock(*second_);
}

std::shared_ptr<std::mutex> sync_mutex_for(const std::filesystem::path& repo_root) {
  const auto key = canonical_repo_key(repo_root);

  std::lock_guard<std::mutex> guard(registry_mutex());
  auto& slot = sync_registry()[key];
  if (auto existing = slot.lock()) {
    return existing;
  }
  auto created = std::make_shared<std::mutex>();
  slot = created;
  return created;
}

} // namespace holder::git
