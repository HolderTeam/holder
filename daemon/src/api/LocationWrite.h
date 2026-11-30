#pragma once

#include "api/AiRuntimeTypes.h"
#include "api/HttpError.h"
#include "api/LocationRead.h"
#include "api/Schemas.h"
#include "api/generated/DaemonTypes.h"
#include "api/support/StorageErrors.h"

#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace holder::platform {
class Db;
}
namespace holder::privacy {
class SecretStore;
}

namespace holder::api {

// Preserve the runtime's existing nested-type spelling; its fields are generated.
using LocationActionResponseData = LocationAction;

} // namespace holder::api
