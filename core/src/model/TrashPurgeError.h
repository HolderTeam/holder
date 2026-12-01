#pragma once

#include <stdexcept>
#include <string>

namespace holder::model {

// The purge target no longer meets its ownership or Trash precondition.
class TrashPurgeError : public std::runtime_error {
 public:
  enum class Kind { NotFound, NotTrashed };

  TrashPurgeError(Kind kind, const std::string& message)
      : std::runtime_error(message),
        kind_(kind) {}

  Kind kind() const { return kind_; }

 private:
  Kind kind_;
};

} // namespace holder::model
