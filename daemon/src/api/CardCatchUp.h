#pragma once

#include "api/Contract.h"

#include <nlohmann/json.hpp>

namespace holder::api {

// Called only after the assistant has resolved a live, listed card in this project.
nlohmann::json catch_up_card(holder_context& core, const contract::CardMetadata& source);

} // namespace holder::api
