#pragma once

#include "ai/AssistantTools.h"

namespace holder::platform {
class Db;
}
namespace holder::index {
class FtsIndexer;
}

namespace holder::api {

enum class LookupDestination { Local, Cloud };

ai::AssistantTools project_lookups(
    LookupDestination destination,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string project_id,
    std::function<void(std::string)> progress,
    bool planning = false
);

} // namespace holder::api
