#pragma once

#include "api/HttpError.h"
#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct AiRunsMissingScope : std::invalid_argument {
  AiRunsMissingScope()
      : std::invalid_argument("Missing project_id or thread_id.") {}
};

struct AiRunNotFound : std::runtime_error {
  AiRunNotFound()
      : std::runtime_error("Run not found.") {}
};

// A run cannot start: no runner or cloud provider is available for it, or the daemon has
// too many streams open. The code says which.
struct AiRunUnavailable : CodedError {
  using CodedError::CodedError;
};

} // namespace holder::api
