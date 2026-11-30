#pragma once

#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

struct AiProviderCatalogMissing : std::runtime_error {
  AiProviderCatalogMissing()
      : std::runtime_error("ai_catalog.yaml models runtime/catalog not found.") {}
};

} // namespace holder::api
