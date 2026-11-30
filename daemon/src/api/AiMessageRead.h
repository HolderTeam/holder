#pragma once

#include "api/CardLinks.h"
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

holder::api::routes::CardLinkListResponse get_ai_message_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& message_id,
    std::optional<int> include_deleted
);

holder::api::routes::CardLinkListResponse get_ai_message_backlinks(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& message_id,
    std::optional<int> include_deleted
);

} // namespace holder::api
