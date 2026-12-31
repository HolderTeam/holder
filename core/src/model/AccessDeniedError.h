#pragma once

#include <stdexcept>

namespace holder::model {

// A Git server answered, but doesn't let this device in. The person has to change something there.
struct AccessDeniedError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

} // namespace holder::model
