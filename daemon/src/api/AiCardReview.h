#pragma once

#include "api/AiRuns.h"

namespace holder::api::review {

std::string local_approver();
std::string reviewed_assistant(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& project,
    const std::string& thread_id,
    const std::string& run_id,
    const std::string& metadata,
    const char* unavailable = nullptr
);
void validate_draft(const AiCardDraft& card);
std::optional<contract::Card> live_connection_card(
    holder_context& core,
    const std::string& project,
    const std::string& id
);
std::string check_addition(
    holder_context& core,
    const contract::Card& source,
    const AiConnectionAddition& item
);
void change_connection(
    holder_context& core,
    const std::string& project,
    const std::string& id,
    const AiConnectionAddition& item,
    bool undo
);

} // namespace holder::api::review
