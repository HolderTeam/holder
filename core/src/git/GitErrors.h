#pragma once

#include <stdexcept>
#include <string>

namespace holder::git {

// The error for [what], with libgit2's reason. Always thrown; a locked repository throws its own
// error from here, so callers can name it.
std::runtime_error git_err(const std::string& what, int rc);

// libgit2's last error, or [fallback] when it gave none.
std::string git_error_message_or_default(const std::string& fallback);

} // namespace holder::git
