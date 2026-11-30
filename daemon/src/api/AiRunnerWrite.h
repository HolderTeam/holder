#pragma once

#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct AiRunnerNotConfigured : std::runtime_error {
  AiRunnerNotConfigured()
      : std::runtime_error("Runner not configured.") {}
};

} // namespace holder::api
