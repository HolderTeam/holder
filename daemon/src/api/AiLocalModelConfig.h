#pragma once

#include "api/AiRuntimeTypes.h"
#include "api/generated/DaemonTypes.h"

namespace holder::platform {
class Db;
}

namespace holder::api {

struct AiLocalModelConfigUpdateRequest {
  std::optional<std::optional<std::string>> fast_model;
  std::optional<std::optional<std::string>> strong_model;
  std::optional<std::optional<std::string>> deep_model;
  std::optional<std::optional<long long>> updated_at;
};

AiLocalModelConfigResponse put_local_model_config(
    holder::platform::Db& db,
    const AiLocalModelConfigUpdateRequest& request
);

} // namespace holder::api
