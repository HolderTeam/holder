#include "api/AiCardReview.h"

#include "ai/AiMessageRepo.h"
#include "ai/AiRunRepo.h"
#include "ai/AiThreadRepo.h"
#include "ai/TitleText.h"
#include "api/CardAccess.h"
#include "api/McpCreation.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/TagExtractor.h"
#include "git/GitOps.h"
#include "git/RepoLocks.h"
#include "history/CardHistory.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <set>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace holder::api {
using review::change_connection;
using review::check_addition;
using review::live_connection_card;
using review::local_approver;
using review::reviewed_assistant;
using review::validate_draft;

using nlohmann::json;
namespace contract = holder::contract;

namespace review {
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

std::string reviewed_assistant(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& project,
    const std::string& thread_id,
    const std::string& run_id,
    const std::string& metadata,
    const char* unavailable
) {
  const auto thread = ai::AiThreadRepo(db).get(thread_id);
  const auto run = ai::AiRunRepo(db).get(run_id);
  if (!thread || thread->project_id != project || !run || run->project_id != project ||
      run->thread_id != thread_id || run->status != "completed" || !run->message_id ||
      !run->chosen_model)
    throw std::invalid_argument(
        unavailable ? unavailable : "Select the original project and completed draft conversation."
    );
  const auto message = ai::AiMessageRepo(db, fts).get(*run->message_id);
  if (!message || message->thread_id != thread_id || message->role != "assistant" ||
      message->deleted_at || message->meta_json != metadata)
    throw std::invalid_argument(
        unavailable ? unavailable : "The completed draft reply is unavailable."
    );
  return *run->chosen_model;
}

void validate_draft(const AiCardDraft& card) {
  if (card.title.size() > 512 || ai::title_text::trim_copy(card.title).empty() ||
      std::ranges::any_of(
          card.title,
          [](unsigned char c) {
            return c < 32 || c == 127;
          }
      ) ||
      card.content.size() > 32768 || card.content.find('\0') != std::string::npos)
    throw std::invalid_argument("Invalid card title or body.");
}

} // namespace review

namespace {
json selection(const AiCardDecision& request) {
  if (request.action != "create" && request.action != "undo")
    throw std::invalid_argument("Unknown card decision.");
  if (request.cards.empty() || request.cards.size() > 8)
    throw std::invalid_argument("Choose one to eight cards.");
  auto cards = json::array();
  for (const auto& card : request.cards) {
    validate_draft(card);
    cards.push_back({{"title", card.title}, {"content", card.content}});
    // Preserve the selection digest of existing approvals.
    if (card.edited_by_user) cards.back()["edited_by_user"] = true;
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
  const auto assistant =
      reviewed_assistant(db, fts, project, request.thread_id, run_id, kCardDraftMetadata);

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
        {"assistant", assistant},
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
        const auto card = contract::create_card(
            core,
            project,
            {draft.title, draft.content, {}, {}, {}, {}, !draft.edited_by_user}
        );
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

AiCardDecisionResponse decide_ai_edit(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    AiCardEditDecision request
) {
  const auto& id = request.card_id;
  const auto& project = request.project_id;
  const bool undo = request.action == "undo";
  if ((!undo && request.action != "apply") || id.empty() || request.source_revision.empty() ||
      request.base_revision.empty() || request.before == request.after ||
      request.before.size() > 32768 || request.after.size() > 32768 ||
      request.after.find('\0') != std::string::npos ||
      ai::title_text::trim_copy(request.after).empty())
    throw std::invalid_argument("Review a nonempty replacement body up to 32 KiB.");

  const auto stored = holder::project::ProjectRepo(db).get(project);
  if (!stored || stored->project_id != project) throw std::invalid_argument("Unknown project.");
  // Hold Core's recursive lock through the check, the update and the receipt.
  // Core's ordinary merge path must never combine an unreviewed revision.
  const auto mutex = holder::git::repo_mutex_for(stored->root_path);
  const std::lock_guard lock(*mutex);
  const auto assistant = reviewed_assistant(
      db,
      fts,
      project,
      request.thread_id,
      run_id,
      edit_metadata(id, request.source_revision)
  );
  std::optional<holder::index::FtsIndexer> own_fts;
  holder::git::RealGitOps local_git;
  holder_context core(db, fts ? *fts : own_fts.emplace(db), git_ops ? git_ops : &local_git);
  const auto result = [&](const std::string& status) {
    return AiCardDecisionResponse{true, {{id, status}}};
  };
  std::optional<contract::Card> current;
  try {
    current = contract::get_card(core, project, id);
  } catch (const contract::NotFound&) {
    // A lost response may have preceded a later removal. Look for a receipt.
  }
  if (current && current->card_id != id) throw std::invalid_argument("Use the complete card ID.");
  const bool matches = current && current->revision == request.base_revision &&
                       current->content == request.before;
  // The digest protects the exact original body used for undo without storing
  // a copy of either body outside the project. Stale comparisons reserve nothing.
  json reviewed = {
      {"thread_id", request.thread_id},
      {"card_id", id},
      {"source_revision", request.source_revision},
      {"base_revision", request.base_revision},
      {"before", request.before},
      {"after", request.after}
  };
  if (request.edited_by_user) reviewed["edited_by_user"] = true;
  using Mode = mcp::Creation::Mode;
  mcp::Creation approval(
      db.path().parent_path() / "assistant-approvals.db",
      "holder",
      project,
      "edit_card",
      run_id,
      reviewed,
      undo      ? Mode::ExistingOnly
      : matches ? Mode::Reserve
                : Mode::Lookup
  );
  json receipt;
  if (approval.previous()) {
    receipt = approval.previous()->at("receipt");
    const auto status = receipt.at("status").get<std::string>();
    if (!undo || status != "updated") return result(status);
    if (!current || current->revision != receipt.at("revision").get<std::string>() ||
        current->content != request.after) {
      receipt["status"] = current ? "changed" : "missing";
      approval.checkpoint(receipt);
      return result(receipt.at("status").get<std::string>());
    }
  } else {
    if (!matches) return result(current ? "stale" : "missing");
    receipt = {
        {"run_id", run_id},
        {"project_id", project},
        {"thread_id", request.thread_id},
        {"card_id", id},
        {"source_revision", request.source_revision},
        {"base_revision", request.base_revision},
        {"before_ai", current->written_by_ai},
        {"assistant", assistant},
        {"approved_by", local_approver()},
        {"approved_at", support::now_epoch_seconds()}
    };
  }

  contract::CardUpdate update;
  update.content = undo ? request.before : request.after;
  update.base_revision = current->revision;
  // Never replay an interrupted mutation with an unknown outcome.
  receipt["status"] = "uncertain";
  approval.checkpoint(receipt);
  try {
    std::optional<holder::git::GitOps::CommitRecord> reversal;
    if (undo && stored->privacy_mode != "encrypted_git")
      reversal.emplace(*core.git, history::kPlanUndoEdit);
    const auto saved = contract::save_assistant_text(
        core,
        project,
        id,
        update,
        undo ? review::restored_credit(receipt.value("before_ai", false))
             : review::edit_credit(*current, request.edited_by_user)
    );
    receipt[undo ? "undo_revision" : "revision"] = saved.revision;
    receipt["status"] = undo ? "undone" : "updated";
    if (undo) {
      receipt["undo_by"] = local_approver();
      receipt["undo_at"] = support::now_epoch_seconds();
    }
  } catch (const contract::RepositoryLocked&) {
    if (undo)
      approval.checkpoint(approval.previous()->at("receipt"));
    else
      approval.release_unused();
    return result("locked");
  } catch (const contract::Conflict&) {
    if (undo)
      approval.checkpoint(approval.previous()->at("receipt"));
    else
      approval.release_unused();
    return result(undo ? "changed" : "stale");
  }
  approval.checkpoint(receipt);
  return result(receipt.at("status").get<std::string>());
}

namespace review {

std::optional<contract::Card> live_connection_card(
    holder_context& core,
    const std::string& project,
    const std::string& id
) {
  try {
    auto card = contract::get_card(core, project, id);
    if (card.project_id == project && card.card_id == id) return card;
  } catch (const contract::NotFound&) {
  }
  return std::nullopt;
}

std::string check_addition(
    holder_context& core,
    const contract::Card& source,
    const AiConnectionAddition& item
) {
  if (item.kind == "tag") {
    if (!holder::core::is_valid_tag(item.value)) return "invalid";
    if (std::ranges::find(source.tags, holder::core::normalize_tag(item.value)) !=
        source.tags.end())
      return "existing";
  } else {
    if (item.value == source.card_id) return "invalid";
    const auto target = live_connection_card(core, source.project_id, item.value);
    if (!target) return "missing";
    for (const auto& link :
         contract::list_card_links(core, source.project_id, source.card_id, true))
      if (link.target_type == contract::LinkTargetType::Card &&
          link.target_project_id == source.project_id && link.target_id == item.value)
        return "existing";
    if (target->revision != item.target_revision) return "target_changed";
  }
  return {};
}

void change_connection(
    holder_context& core,
    const std::string& project,
    const std::string& id,
    const AiConnectionAddition& item,
    bool undo
) {
  if (item.kind == "tag") {
    if (undo)
      contract::remove_card_tag(core, project, id, item.value);
    else
      contract::add_card_tag(core, project, id, item.value);
  } else if (undo) {
    contract::remove_card_link(
        core,
        project,
        id,
        contract::RemoveCardLinkTargetType::Card,
        item.value,
        "ref",
        std::nullopt
    );
  } else {
    contract::NewLink link{};
    link.target_type = contract::NewLinkTargetType::Card;
    link.target_id = item.value;
    link.if_absent = true;
    contract::add_card_link(core, project, id, link);
  }
}
} // namespace review

AiCardDecisionResponse decide_ai_connections(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    AiConnectionDecision request
) {
  const auto& project = request.project_id;
  const auto& id = request.card_id;
  const bool undo = request.action == "undo";
  if ((!undo && request.action != "apply") || id.empty() || request.source_revision.empty() ||
      request.base_revision.empty() || request.additions.empty() || request.additions.size() > 8)
    throw std::invalid_argument("Choose one to eight additions for a saved card.");

  json reviewed = {
      {"card_id", id},
      {"source_revision", request.source_revision},
      {"base_revision", request.base_revision},
      {"thread_id", request.thread_id},
      {"items", json::array()}
  };
  for (const auto& item : request.additions) {
    if ((item.kind != "tag" && item.kind != "link") || item.value.empty() ||
        item.value.size() > 256 || item.value.find('\0') != std::string::npos ||
        (item.kind == "tag") != item.target_revision.empty())
      throw std::invalid_argument("Use a tag or a reviewed card ID and revision.");
    reviewed["items"].push_back({item.kind, item.value, item.target_revision});
  }

  const auto stored = holder::project::ProjectRepo(db).get(project);
  if (!stored || stored->project_id != project) throw std::invalid_argument("Unknown project.");
  // Core's tag and link writes also take this recursive lock. All selected
  // additions share one reviewed revision, including when earlier items change it.
  const auto mutex = holder::git::repo_mutex_for(stored->root_path);
  const std::lock_guard lock(*mutex);
  const auto assistant = reviewed_assistant(
      db,
      fts,
      project,
      request.thread_id,
      run_id,
      connections_metadata(id, request.source_revision)
  );
  std::optional<holder::index::FtsIndexer> own_fts;
  holder_context core(db, fts ? *fts : own_fts.emplace(db), git_ops);
  auto source = live_connection_card(core, project, id);
  const bool fresh = source && source->revision == request.base_revision;
  using Mode = mcp::Creation::Mode;
  mcp::Creation approval(
      db.path().parent_path() / "assistant-approvals.db",
      "holder",
      project,
      "connections",
      run_id,
      reviewed,
      undo    ? Mode::ExistingOnly
      : fresh ? Mode::Reserve
              : Mode::Lookup
  );
  json receipt;
  if (approval.previous()) {
    receipt = approval.previous()->at("receipt");
  } else {
    // No reservation for a stale review. A person can review a new base.
    receipt = {
        {"run_id", run_id},
        {"project_id", project},
        {"thread_id", request.thread_id},
        {"card_id", id},
        {"source_revision", request.source_revision},
        {"base_revision", request.base_revision},
        {"revision", request.base_revision},
        {"changes", json::array()},
        {"assistant", assistant},
        {"approved_by", local_approver()},
        {"approved_at", support::now_epoch_seconds()},
        {"items", std::vector<std::string>(request.additions.size())}
    };
    if (fresh) approval.checkpoint(receipt);
  }
  if (undo && !receipt.contains("undo_at")) {
    receipt["undo_at"] = support::now_epoch_seconds();
    receipt["undo_by"] = local_approver();
    approval.checkpoint(receipt);
  }

  AiCardDecisionResponse response{true, {}};
  std::set<std::pair<std::string, std::string>> seen;
  bool interrupted = false;
  for (std::size_t i = 0; i < request.additions.size(); ++i) {
    const auto& item = request.additions[i];
    auto& slot = receipt.at("items").at(i);
    const auto value = item.kind == "tag" ? holder::core::normalize_tag(item.value) : item.value;
    const bool duplicate = !seen.emplace(item.kind, value).second;
    const auto previous = slot.get<std::string>();
    // A retry can find the pre-write checkpoint left by an interrupted save.
    if (previous == "uncertain") interrupted = true;
    const bool pending = previous.empty() || previous == "locked";
    if (undo ? previous == "added" : pending && !receipt.contains("undo_at")) {
      std::string status;
      if (interrupted)
        status = "not_attempted";
      else if (!source)
        status = "missing";
      else if (duplicate)
        status = "duplicate";
      else if (!undo)
        status = check_addition(core, *source, item);
      if (status.empty() && source->revision != receipt.at("revision").get<std::string>())
        status = undo || approval.previous() ? "changed" : "stale";
      if (status.empty()) {
        // A crash or an indeterminate save must never cause a replay or a
        // removal of an addition that this batch cannot prove it made.
        slot = "uncertain";
        approval.checkpoint(receipt);
        try {
          change_connection(core, project, id, item, undo);
          source = live_connection_card(core, project, id);
          // Keep an audit trail back to each Core save without copying
          // tag text, card titles or reasons into a separate local database.
          if (source) {
            json change = {
                {"index", i},
                {"kind", item.kind},
                {"action", request.action},
                {"revision", source->revision}
            };
            if (item.kind == "link") change["target_id"] = item.value;
            receipt["changes"].push_back(std::move(change));
            receipt["revision"] = source->revision;
          }
          status = undo ? "undone" : "added";
        } catch (const contract::RepositoryLocked&) {
          slot = undo ? "added" : "locked";
          approval.checkpoint(receipt);
          response.data.push_back({id, "locked"});
          continue;
        } catch (const contract::Error&) {
          status = "uncertain";
          interrupted = true;
        }
      }
      slot = status;
      if (fresh || approval.previous()) approval.checkpoint(receipt);
    }
    response.data.push_back({id, slot.get<std::string>()});
  }
  return response;
}

} // namespace holder::api
