#pragma once

#include <stdexcept>

namespace holder::scripts {

struct PythonBusy : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct PythonUnavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};

} // namespace holder::scripts
