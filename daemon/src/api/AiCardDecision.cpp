#include "api/AiRuns.h"

#include "ai/AiMessageRepo.h"
#include "ai/AiRunRepo.h"
#include "ai/AiThreadRepo.h"
#include "ai/TitleText.h"
#include "api/McpCreation.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "git/RepoLocks.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace holder::api {
namespace {

using nlohmann::json;
namespace contract = holder::contract;

// Holder's local API authenticates the device profile, not a cloud account.
// Never take the approver or assistant identity from the draft text or POST.
std::string local_approver() {
#ifdef _WIN32
  const auto* name = std::getenv("USERNAME");
  return name && *name ? name : "Local Windows user";
#else
  return "uid:" + std::to_string(getuid());
#endif
}

json selection(const AiCardDecision& request) {
  if (request.action != "create" && request.action != "undo")
    throw std::invalid_argument("Unknown card decision.");
  if (request.cards.empty() || request.cards.size() > 8)
    throw std::invalid_argument("Choose one to eight cards.");
  auto cards = json::array();
  for (const auto& card : request.cards) {
    if (card.title.size() > 512 || ai::title_text::trim_copy(card.title).empty() ||
        std::ranges::any_of(
            card.title,
            [](unsigned char c) {
              return c < 32 || c == 127;
            }
        ) ||
        card.content.size() > 32768 || card.content.find('\0') != std::string::npos)
      throw std::invalid_argument("Invalid card title or body.");
    cards.push_back({{"title", card.title}, {"content", card.content}});
  }
  return {{"thread_id", request.thread_id}, {"cards", std::move(cards)}};
}

void undo_created(
    holder_context& core,
    const std::string& project,
    mcp::Creation& approval,
    json& receipt
) {
  const holder::card::CardRepo cards(core.db);
  for (auto& item : receipt.at("items")) {
    if (item.at("status") != "created") continue;
    const auto id = item.at("card_id").get<std::string>();
    const auto card = cards.find_by_id(project, id, holder::model::CardScope::Live);
    if (!card) {
      item["status"] = "missing";
    } else if (contract::get_card(core, project, id).revision !=
                   item.at("revision").get<std::string>() ||
               !cards.list_children(project, id).empty() ||
               !contract::list_card_attachments(core, project, id).empty()) {
      item["status"] = "changed";
    } else {
      // A lost reply, or restoring the card after undo, cannot trash it again.
      item["status"] = "uncertain";
      approval.checkpoint(receipt);
      contract::trash_card(core, project, id, contract::TrashCardChildren::Promote);
      item["status"] = "undone";
    }
    approval.checkpoint(receipt);
  }
}

} // namespace

AiCardDecisionResponse decide_ai_cards(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    AiCardDecision request
) {
  const auto reviewed = selection(request);
  const auto& project = request.project_id;
  const auto stored = holder::project::ProjectRepo(db).get(project);
  if (!stored || stored->project_id != project) throw std::invalid_argument("Unknown project.");

  // Hold the same recursive project lock as Core from validation through the
  // writes. In particular a save must not race the revision check before undo.
  const auto mutex = holder::git::repo_mutex_for(stored->root_path);
  const std::lock_guard lock(*mutex);
  const auto thread = ai::AiThreadRepo(db).get(request.thread_id);
  const auto run = ai::AiRunRepo(db).get(run_id);
  if (!thread || thread->project_id != project || !run || run->project_id != project ||
      run->thread_id != request.thread_id || run->status != "completed" || !run->message_id ||
      !run->chosen_model)
    throw std::invalid_argument("Select the original project and completed draft conversation.");
  const auto message = ai::AiMessageRepo(db, fts).get(*run->message_id);
  if (!message || message->thread_id != request.thread_id || message->role != "assistant" ||
      message->deleted_at || message->meta_json != kCardDraftMetadata)
    throw std::invalid_argument("The completed draft reply is unavailable.");

  std::optional<holder::index::FtsIndexer> own_fts;
  holder_context core(db, fts ? *fts : own_fts.emplace(db), git_ops);
  const bool undo = request.action == "undo";
  // Separate from external MCP credentials, grants and receipts. Only the
  // selection digest and this local audit record are persisted, never bodies.
  mcp::Creation approval(
      db.path().parent_path() / "assistant-approvals.db",
      "holder",
      project,
      "create_cards",
      run_id,
      reviewed,
      undo ? mcp::Creation::Mode::ExistingOnly : mcp::Creation::Mode::Reserve
  );
  json receipt;
  if (approval.previous()) {
    receipt = approval.previous()->at("receipt");
  } else {
    receipt = {
        {"run_id", run_id},
        {"project_id", project},
        {"thread_id", request.thread_id},
        {"assistant", *run->chosen_model},
        {"approved_by", local_approver()},
        {"approved_at", support::now_epoch_seconds()},
        {"items", json::array()}
    };
  }
  if (!undo && !receipt.contains("undo_at")) {
    // Only resume slots that never entered Core or were rolled back under
    // a repository lock. An uncertain slot is never replayed.
    auto& items = receipt.at("items");
    while (items.size() < request.cards.size()) {
      const auto& draft = request.cards.at(items.size());
      items.push_back({{"card_id", ""}, {"status", "uncertain"}});
      approval.checkpoint(receipt);
      try {
        const auto card =
            contract::create_card(core, project, {draft.title, draft.content, {}, {}, {}, {}});
        auto& outcome = items.back();
        outcome = {{"card_id", card.card_id}, {"revision", card.revision}, {"status", "created"}};
      } catch (const contract::RepositoryLocked&) {
        items.erase(items.end() - 1);
        approval.checkpoint(receipt);
        break;
      } catch (const contract::Error&) {
        break;
      }
      approval.checkpoint(receipt);
    }
  }
  if (undo) {
    receipt["undo_by"] = local_approver();
    receipt["undo_at"] = support::now_epoch_seconds();
    approval.checkpoint(receipt);
    undo_created(core, project, approval, receipt);
  }
  AiCardDecisionResponse response{true, {}};
  for (const auto& item : receipt.at("items"))
    response.data.push_back(
        {item.at("card_id").get<std::string>(), item.at("status").get<std::string>()}
    );
  response.data.resize(request.cards.size(), {"", "not_created"});
  return response;
}

} // namespace holder::api
