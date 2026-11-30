#pragma once
#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {
struct AiMessageNotFound : std::runtime_error {
  AiMessageNotFound()
      : std::runtime_error("AI message not found.") {}
};
} // namespace holder::api
