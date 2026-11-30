#pragma once

#include "api/AiRuntimeTypes.h"
#include "api/Schemas.h"
#include "api/generated/DaemonTypes.h"

#include <stdexcept>
#include <string>

namespace holder::platform {
class Db;
}
namespace holder::privacy {
class SecretStore;
}

namespace holder::api {

struct LocationNotFound : std::runtime_error {
  explicit LocationNotFound(const std::string& message = "location not found")
      : std::runtime_error(message) {}
};

} // namespace holder::api
