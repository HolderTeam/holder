#pragma once

#include "api/generated/DaemonTypes.h"

#include <optional>
#include <stdexcept>
#include <string>

namespace holder::platform {
class Db;
}
namespace holder::index {
class FtsIndexer;
}

namespace holder::api {

struct AiMessageNotFound : std::runtime_error {
  AiMessageNotFound()
      : std::runtime_error("AI message not found.") {}
};

} // namespace holder::api
