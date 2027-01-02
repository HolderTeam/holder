#pragma once

#include <stdexcept>

namespace holder::scripts {

// It hasn't been allowed on this computer, or not as it is now.
struct ScriptNotAllowed : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ScriptBusy : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ScriptUnavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ScriptNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

} // namespace holder::scripts
