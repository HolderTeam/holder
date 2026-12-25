#pragma once

#include <stdexcept>
#include <string>

namespace holder::model {

// Git's own lock files stop a write: another Git program is using the repository, or one stopped
// before it finished and left them behind.
struct GitLockedError : std::runtime_error {
  explicit GitLockedError(const std::string& detail)
      : std::runtime_error(
            "Another program is using this project's Git repository, or one stopped before it "
            "finished and left it locked. (" +
            detail + ")"
        ) {}
};

} // namespace holder::model
