#pragma once

#include "api/AiMessageRead.h"
#include "model/ConflictError.h"

#include <stdexcept>

namespace holder::api {

struct AiCaptureNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct AiMessageThreadNotFound : std::invalid_argument {
  AiMessageThreadNotFound()
      : std::invalid_argument("Thread not found.") {}
};

// The message is in the trash (or, for restore, is not).
struct AiMessageWrongState : std::invalid_argument {
  using std::invalid_argument::invalid_argument;
};

} // namespace holder::api
