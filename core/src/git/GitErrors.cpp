#include "git/GitErrors.h"

#include "model/GitLockedError.h"

#include <git2.h>

#include <cerrno>
#include <system_error>

namespace holder::git {

// libgit2 words a TLS connection that reached the time limit as some form of "SSL error: Resource
// temporarily unavailable".
static std::string readable(const std::string& message) {
  static const std::string would_block = std::generic_category().message(EAGAIN);
  return message.starts_with("SSL error:") && message.ends_with(would_block)
             ? "The server stopped answering: timed out"
             : message;
}

std::runtime_error git_err(const std::string& what, int rc) {
  const git_error* e = git_error_last();
  std::string msg = what + " (rc=" + std::to_string(rc) + ")";
  if (e && e->message) {
    msg += ": ";
    msg += readable(e->message);
  }
  if (rc == GIT_ELOCKED) throw holder::model::GitLockedError(msg);
  return std::runtime_error(msg);
}

std::string git_error_message_or_default(const std::string& fallback) {
  const git_error* e = git_error_last();
  if (e && e->message) return readable(e->message);
  return fallback; // LCOV_EXCL_LINE
}

} // namespace holder::git
