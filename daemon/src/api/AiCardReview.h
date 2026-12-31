#pragma once

#include "api/AiRuns.h"
#include "card/CardFrontMatter.h"

#include <functional>

namespace holder::api::mcp {
class Creation;
}

namespace holder::api::review {

// A correction to a person's own text belongs in History, without claiming authorship.
inline holder::core::AiCredit edit_credit(const contract::Card& card, bool edited_by_user) {
  using holder::core::AiCredit;
  if (edited_by_user) return AiCredit::None;
  return card.written_by_ai || card.content.find_first_not_of(" \t\r\n") == std::string::npos
             ? AiCredit::Written
             : AiCredit::Edited;
}

inline holder::core::AiCredit restored_credit(bool written_by_ai) {
  return written_by_ai ? holder::core::AiCredit::Written : holder::core::AiCredit::None;
}

std::string record_plan_save(
    holder_context& core,
    mcp::Creation& approval,
    const nlohmann::json& receipt,
    nlohmann::json& item,
    bool undo,
    const std::function<std::string()>& write
);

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
