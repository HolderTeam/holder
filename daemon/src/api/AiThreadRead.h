#pragma once

#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct AiThreadNotFound : std::runtime_error {
  AiThreadNotFound()
      : std::runtime_error("AI thread not found.") {}
};

} // namespace holder::api
