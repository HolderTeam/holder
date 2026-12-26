#include "git/CommitAuthor.h"

#include <spdlog/spdlog.h>

#include <exception>
#include <mutex>
#include <string_view>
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

std::optional<std::string> username_in(const std::string& email) {
  const auto at = email.rfind('@');
  if (at == std::string::npos) return std::nullopt;
  const auto host = std::string_view(email).substr(at + 1);
  if (!host.starts_with("users.noreply.") && !host.starts_with("noreply.")) return std::nullopt;
  auto name = email.substr(0, at);
  // The account's number comes first. GitHub's older addresses have none, and its usernames can
  // themselves start with a number and a hyphen.
  const auto digits = name.find_first_not_of("0123456789");
  if (digits != 0 && digits != std::string::npos &&
      (name[digits] == '+' || (name[digits] == '-' && host != "users.noreply.github.com")))
    name.erase(0, digits + 1);
  if (name.empty()) return std::nullopt;
  return name;
}

} // namespace holder::git
