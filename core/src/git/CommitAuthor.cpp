#include "git/CommitAuthor.h"

#include <spdlog/spdlog.h>

#include <exception>
#include <mutex>
#include <utility>

namespace holder::git {
namespace {

std::mutex source_mutex;

CommitAuthorSource& source_locked() {
  static CommitAuthorSource source;
  return source;
}

} // namespace

CommitAuthorScope::CommitAuthorScope(CommitAuthorSource source) {
  std::lock_guard lock(source_mutex);
  previous_ = std::exchange(source_locked(), std::move(source));
}

CommitAuthorScope::~CommitAuthorScope() {
  std::lock_guard lock(source_mutex);
  source_locked() = std::move(previous_);
}

std::optional<CommitAuthor> commit_author_for(const std::string& remote_url) {
  CommitAuthorSource source;
  {
    std::lock_guard lock(source_mutex);
    source = source_locked();
  }
  if (!source) return std::nullopt;
  try {
    return source(remote_url);
  } catch (const std::exception& error) {
    spdlog::warn("couldn't tell who is making a change: {}", error.what());
    return std::nullopt;
  }
}

} // namespace holder::git
