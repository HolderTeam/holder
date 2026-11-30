#pragma once

#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct StaticFileNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

} // namespace holder::api
