#pragma once

#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct AiNudgeNotFound : std::runtime_error {
  AiNudgeNotFound()
      : std::runtime_error("Nudge not found.") {}
};

} // namespace holder::api
