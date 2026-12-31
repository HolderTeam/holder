#include "api/AiCardReview.h"

#include "ai/TitleText.h"
#include "api/AiTagAssignments.h"
#include "api/CardAccess.h"
#include "api/McpCreation.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "card/TagExtractor.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "history/CardHistory.h"
#include "identity/Uuid.h"
#include "project/ProjectRepo.h"

#include <mutex>
#include <set>

namespace holder::api {
namespace {

using nlohmann::json;
using review::live_connection_card;

// Only the reviewed source and creations in this selection are writable.
// Order is part of the decision, so no addition can precede its dependencies.
json selection(const AiPlanDecision& request) {
  if ((request.action != "apply" && request.action != "undo") || request.card_id.empty() ||
      request.source_revision.empty() || request.changes.empty() || request.changes.size() > 16 ||
      request.before.size() > 8192)
    throw std::invalid_argument("Review one to sixteen changes on a saved card.");
  std::set<std::string> sources{"source"};
  bool edit = false;
  bool additions = false;
  auto changes = json::array();
  for (const auto& row : request.changes) {
    const bool destination = row.kind == "link" && row.value == "existing";
    if ((row.kind != "create" && !row.title.empty()) || destination != !row.target_id.empty() ||
        destination != !row.target_revision.empty() ||
        (destination && (row.target_id == request.card_id || row.target_id.size() > 256)) ||
        row.value.find('\0') != std::string::npos)
      throw std::invalid_argument("Unexpected fields in the plan.");
    if (row.kind == "create") {
      if (additions || edit || row.source.size() != 1 || row.source[0] < 'A' ||
          row.source[0] > 'H' || !sources.insert(row.source).second)
        throw std::invalid_argument("Declare each new card once before using it.");
      review::validate_draft({row.title, row.value});
    } else if (row.kind == "edit") {
      if (edit || additions || row.source != "source" || row.value.size() > 32768 ||
          row.value == request.before || ai::title_text::trim_copy(row.value).empty())
        throw std::invalid_argument("Review one replacement for the source before any additions.");
      edit = true;
    } else {
      additions = true;
      if (!sources.contains(row.source))
        throw std::invalid_argument("An addition depends on an excluded card.");
      if (row.kind == "link") {
        if (!destination && (row.value == row.source || !sources.contains(row.value)))
          throw std::invalid_argument("Review both ends of each link.");
      } else if (row.kind != "tag" || row.value.size() > 256 ||
                 !holder::core::is_valid_tag(row.value)) {
        throw std::invalid_argument("Choose a valid tag or link.");
      }
    }
    changes.push_back(json::array(
        {row.kind, row.source, row.title, row.value, row.target_id, row.target_revision}
    ));
    if (row.edited_by_user) changes.back().push_back(true);
  }
  if (!edit && !request.before.empty()) throw std::invalid_argument("Unexpected original body.");
  return {
      {"thread_id", request.thread_id},
      {"card_id", request.card_id},
      {"source_revision", request.source_revision},
      {"before", request.before},
      {"changes", std::move(changes)}
  };
}

bool targets_match(holder_context& core, const AiPlanDecision& request) {
  for (const auto& row : request.changes) {
    if (row.target_id.empty()) continue;
    const auto card = live_connection_card(core, request.project_id, row.target_id);
    if (!card || card->revision != row.target_revision) return false;
  }
  return true;
}

json snapshot(const contract::Card& card) {
  return {{"id", card.card_id}, {"revision", card.revision}};
}

bool sources_match(holder_context& core, const std::string& project, const json& cards) {
  for (const auto& state : cards) {
    const auto card = live_connection_card(core, project, state.at("id").get<std::string>());
    if (!card || card->revision != state.at("revision").get<std::string>()) return false;
  }
  return true;
}

std::string card_id(const json& cards, const std::string& key) {
  return cards.at(key).at("id").get<std::string>();
}

AiConnectionAddition connection(const AiPlanChange& row, const json& cards) {
  if (row.kind == "tag" || !row.target_id.empty())
    return {row.kind, row.kind == "tag" ? row.value : row.target_id, row.target_revision};
  const auto& target = cards.at(row.value);
  return {"link", card_id(cards, row.value), target.at("revision").get<std::string>()};
}

const char* plan_commit_message(const json& item, bool undo) {
  const auto& kind = item.at("kind");
  if (!undo && item.value("written_by_ai", false))
    return kind == "create" ? history::kAiCreate : history::kAiEdit;
  if (kind == "create") return undo ? history::kPlanUndoCreate : history::kPlanCreate;
  if (kind == "link") return undo ? history::kPlanUndoLink : history::kPlanLink;
  if (kind == "tag") return undo ? history::kPlanUndoTag : history::kPlanTag;
  return undo ? history::kPlanUndoEdit : history::kPlanEdit;
}

std::string apply_row(
    holder_context& core,
    const std::string& project,
    const AiPlanChange& row,
    json& cards,
    json& item
) {
  if (row.kind == "create") {
    const auto card = contract::create_card(
        core,
        project,
        {row.title, row.value, {}, {}, {}, {}, !row.edited_by_user}
    );
    cards[row.source] = snapshot(card);
    item["card_id"] = card.card_id;
    item["revision"] = card.revision;
    return "created";
  }
  const auto id = card_id(cards, row.source);
  const auto source = live_connection_card(core, project, id);
  if (!source || source->revision != cards.at(row.source).at("revision").get<std::string>())
    return "changed";
  if (row.kind == "edit") {
    contract::CardUpdate update;
    update.content = row.value;
    update.base_revision = source->revision;
    item["before_ai"] = source->written_by_ai;
    const auto saved =
        contract::save_assistant_text(core, project, id, update, !row.edited_by_user);
    cards[row.source] = snapshot(saved);
    item["revision"] = saved.revision;
    return "updated";
  }
  const auto addition = connection(row, cards);
  if (row.kind == "link") item["target_id"] = addition.value;
  const auto skip = review::check_addition(core, *source, addition);
  if (!skip.empty()) return skip;
  review::change_connection(core, project, id, addition, false);
  const auto saved = live_connection_card(core, project, id);
  if (!saved) return "uncertain";
  cards[row.source] = snapshot(*saved);
  item["revision"] = saved->revision;
  return "added";
}

// The ledger holds IDs and revisions, never a second copy of titles or bodies.
// A pre-write checkpoint makes an interrupted operation terminal on replay.
bool apply_plan(
    holder_context& core,
    const AiPlanDecision& request,
    mcp::Creation& approval,
    json& receipt
) {
  auto& items = receipt.at("items");
  auto& cards = receipt.at("cards");
  if (!items.empty() && items.back().at("status") != "created" &&
      items.back().at("status") != "updated" && items.back().at("status") != "added" &&
      items.back().at("status") != "existing")
    return false;
  if (items.size() == request.changes.size()) return false;
  const bool ready = sources_match(core, request.project_id, cards) && targets_match(core, request);
  while (items.size() < request.changes.size()) {
    const auto& row = request.changes.at(items.size());
    const auto id = row.kind == "create" ? std::string() : card_id(cards, row.source);
    receipt.erase("locked");
    items.push_back({{"kind", row.kind}, {"card_id", id}, {"status", "uncertain"}});
    auto& item = items.back();
    if (!ready) {
      item["status"] = "changed";
      approval.checkpoint(receipt);
      break;
    }
    if (row.kind == "create" || row.kind == "edit") item["written_by_ai"] = !row.edited_by_user;
    if (row.kind != "create") item["before_revision"] = cards.at(row.source).at("revision");
    approval.checkpoint(receipt);
    try {
      item["status"] = review::record_plan_save(core, approval, receipt, item, false, [&] {
        return apply_row(core, request.project_id, row, cards, item);
      });
    } catch (const contract::RepositoryLocked&) {
      // Core confirmed it wrote nothing. Only this slot can be retried.
      items.erase(items.end() - 1);
      receipt["locked"] = true;
      approval.checkpoint(receipt);
      return true;
    } catch (const contract::Error&) {
      return false;
    }
    approval.checkpoint(receipt);
    if (item.at("status") == "uncertain" || item.at("status") == "changed" ||
        item.at("status") == "target_changed" || item.at("status") == "missing")
      break;
  }
  return false;
}

// Reverse connections before edits and creations. The current revision advances
// after each reversal so two changes to one card can be undone together.
std::string undo_row(
    holder_context& core,
    const AiPlanDecision& request,
    const AiPlanChange& row,
    json& cards,
    json& item
) {
  const auto& project = request.project_id;
  const auto id = item.at("card_id").get<std::string>();
  const auto current = live_connection_card(core, project, id);
  if (!current) return "missing";
  if (current->revision != cards.at(row.source).at("revision").get<std::string>()) return "changed";
  if (row.kind == "create") {
    // Children, attachments and incoming references can arrive without changing
    // the card file. Never trash a card that later work still depends on.
    if (!holder::card::CardRepo(core.db).list_children(project, id).empty() ||
        !contract::list_card_attachments(core, project, id).empty() ||
        !contract::list_card_backlinks(
             core,
             project,
             id,
             contract::ListCardBacklinksScope::AllAvailable,
             true
        )
             .empty())
      return "kept";
    item["undo_revision"] =
        contract::trash_card(core, project, id, contract::TrashCardChildren::Promote).revision;
    return "undone";
  }
  if (row.kind == "edit") {
    if (current->content != row.value) return "changed";
    contract::CardUpdate update;
    update.content = request.before;
    update.base_revision = current->revision;
    const auto restored =
        contract::save_assistant_text(core, project, id, update, item.value("before_ai", false));
    cards[row.source] = snapshot(restored);
    item["undo_revision"] = restored.revision;
  } else {
    review::change_connection(core, project, id, connection(row, cards), true);
    const auto restored = live_connection_card(core, project, id);
    if (!restored) return "uncertain";
    cards[row.source] = snapshot(*restored);
    item["undo_revision"] = restored->revision;
  }
  return "undone";
}

bool confirmed(const json& item) {
  const auto& status = item.at("status");
  return status == "created" || status == "updated" || status == "added";
}

void undo_plan(
    holder_context& core,
    const AiPlanDecision& request,
    mcp::Creation& approval,
    json& receipt
) {
  if (!receipt.contains("undo_at")) {
    receipt["undo_by"] = review::local_approver();
    receipt["undo_at"] = support::now_epoch_seconds();
    approval.checkpoint(receipt);
  }
  auto& items = receipt.at("items");
  for (std::size_t i = items.size(); i > 0; --i) {
    auto& item = items.at(i - 1);
    if (!confirmed(item)) continue;
    if (item.contains("undo") && item.at("undo") != "locked") {
      if (item.at("undo") == "uncertain") return;
      continue;
    }
    item["undo"] = "uncertain";
    approval.checkpoint(receipt);
    try {
      const auto& row = request.changes.at(i - 1);
      item["undo"] = review::record_plan_save(core, approval, receipt, item, true, [&] {
        return undo_row(core, request, row, receipt.at("cards"), item);
      });
    } catch (const contract::RepositoryLocked&) {
      item["undo"] = "locked";
    } catch (const contract::Error&) {
      return;
    }
    approval.checkpoint(receipt);
    if (item.at("undo") == "locked" || item.at("undo") == "uncertain") return;
  }
}

// Keep the index entry visible even when its receipt cannot be read. Never
// substitute a different run, current card or recent Git commit.
AiAssignment history_entry(const std::string& project, const std::string& id, const json& receipt) {
  const AiAssignment missing{.assignment_id = id};
  if (!receipt.is_object()) return missing;
  try {
    if (receipt.at("project_id") != project || receipt.at("assignment_id") != id) return missing;
    const auto& steps = receipt.at("steps");
    const auto& items = receipt.at("items");
    if (!steps.is_array() || steps.size() > 16 || !items.is_array() || items.size() > steps.size())
      return missing;
    AiAssignment result{
        id,
        receipt.at("assistant").get<std::string>(),
        receipt.at("approved_by").get<std::string>(),
        receipt.at("approved_at").get<long long>(),
        {}
    };
    for (std::size_t i = 0; i < steps.size(); ++i) {
      const auto kind = steps.at(i).get<std::string>();
      if (i >= items.size()) {
        const bool locked = i == items.size() && receipt.value("locked", false);
        result.changes.push_back({.kind = kind, .status = locked ? "locked" : "not_attempted"});
        continue;
      }
      const auto& item = items.at(i);
      if (item.at("kind") != kind) return missing;
      const bool pending = receipt.contains("undo_at") && !receipt.contains("history_undo") &&
                           confirmed(item);
      result.changes.push_back(
          {kind,
           item.at("card_id").get<std::string>(),
           item.value("target_id", ""),
           item.at("status").get<std::string>(),
           item.value("commit_oid", ""),
           item.value("undo", pending ? "undo_pending" : ""),
           item.value("undo_oid", "")}
      );
      if (item.contains("source_id"))
        result.changes.back().source_id = item.at("source_id").get<std::string>();
    }
    return result;
  } catch (const json::exception&) {
    return missing;
  }
}

// The version Git has of a card whose file it takes for unchanged, or nothing. It's not always the
// file's own: Git for Windows gives the files it writes Windows line endings.
std::string version_in_git(
    holder_context& core,
    const std::string& project_id,
    const std::string& card_id
) {
  try {
    holder::git::GitRepo repo;
    repo.open_existing(holder::project::ProjectRepo(core.db).get(project_id).value().root_path);
    const auto path = holder::core::card_rel_path(card_id);
    const auto head = repo.head_oid();
    if (!head || !repo.path_is_clean(path)) return {};
    return repo.blob_oid_at(*head, path).value_or("");
  } catch (const std::exception&) {
    return {}; // The save can't be undone from History then.
  }
}

} // namespace

std::string review::record_plan_save(
    holder_context& core,
    mcp::Creation& approval,
    const json& receipt,
    json& item,
    bool undo,
    const std::function<std::string()>& write
) {
  const auto* key = undo ? "undo_oid" : "commit_oid";
  holder::git::GitOps::CommitRecord save(*core.git, plan_commit_message(item, undo));
  const auto project = receipt.at("project_id").get<std::string>();
  const bool changes_card = !undo && item.at("kind") != "create";
  const auto before = changes_card
                          ? version_in_git(core, project, item.at("card_id").get<std::string>())
                          : std::string();
  try {
    auto outcome = write();
    if (!save.oid.empty()) {
      item[key] = save.oid;
      // Undo from History compares these with Git. A change that somebody hadn't saved in Git
      // before this leaves the first one empty, as it's now part of this save.
      if (changes_card) item["before_revision"] = before;
      if (!undo)
        item["revision"] = version_in_git(core, project, item.at("card_id").get<std::string>());
    }
    return outcome;
  } catch (...) {
    // Git can succeed before the database commit fails. Keep the ID for
    // investigation even if Core compensated the write. The pre-write
    // "uncertain" status remains authoritative and prevents replay.
    if (!save.oid.empty()) {
      item[key] = save.oid;
      approval.checkpoint(receipt);
    }
    throw;
  }
}

AiAssignmentPage get_ai_assignments(
    holder::platform::Db& db,
    TagAssignments* tag_assignments,
    std::string project_id,
    std::optional<std::string> cursor
) {
  if (!holder::project::ProjectRepo(db).get(project_id))
    throw std::invalid_argument("Unknown project.");
  AiAssignmentPage page{true, {}, ""};
  const auto path = db.path().parent_path() / "assistant-approvals.db";
  for (const auto& [id, receipt] :
       mcp::Creation::assignments(path, project_id, cursor.value_or(""))) {
    if (page.data.size() == 20) {
      page.next_cursor = page.data.back().assignment_id;
      break;
    }
    auto entry = history_entry(project_id, id, receipt);
    if (receipt.is_object() && receipt.contains("delegation")) {
      entry.delegation_status = receipt.value("delegation", "interrupted");
      if ((entry.delegation_status == "running" || entry.delegation_status == "locked") &&
          (!tag_assignments || !tag_assignments->active(id)))
        entry.delegation_status = "interrupted";
      if (entry.delegation_status == "interrupted") {
        for (auto& change : entry.changes)
          if (change.status == "awaiting_model") change.status = "discarded";
      }
    }
    page.data.push_back(std::move(entry));
  }
  return page;
}

AiCardDecisionResponse decide_ai_plan(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    AiPlanDecision request
) {
  const auto reviewed = selection(request);
  const auto& project = request.project_id;
  const auto stored = holder::project::ProjectRepo(db).get(project);
  if (!stored || stored->project_id != project) throw std::invalid_argument("Unknown project.");
  const auto mutex = holder::git::repo_mutex_for(stored->root_path);
  const std::lock_guard lock(*mutex);
  const bool undo = request.action == "undo";
  const auto assistant = review::reviewed_assistant(
      db,
      fts,
      project,
      request.thread_id,
      run_id,
      plan_metadata(request.card_id, request.source_revision),
      undo ? "This plan can no longer be undone here. Check the cards it changed." : nullptr
  );
  std::optional<holder::index::FtsIndexer> own_fts;
  holder::git::RealGitOps local_git;
  holder_context core(db, fts ? *fts : own_fts.emplace(db), git_ops ? git_ops : &local_git);
  const auto source = live_connection_card(core, project, request.card_id);
  const bool fresh = source && source->revision == request.source_revision &&
                     targets_match(core, request);
  using Mode = mcp::Creation::Mode;
  mcp::Creation approval(
      db.path().parent_path() / "assistant-approvals.db",
      "holder",
      project,
      "plan",
      run_id,
      reviewed,
      undo    ? Mode::ExistingOnly
      : fresh ? Mode::Reserve
              : Mode::Lookup
  );
  json receipt;
  if (approval.previous()) {
    receipt = approval.previous()->at("receipt");
    // A partial undo can leave a mix of old and newer versions. The original
    // review no longer describes the selection that is safe to reverse.
    if (receipt.contains("history_undo"))
      throw std::invalid_argument("Continue undoing this assignment in project History.");
  } else {
    if (!fresh) return {true, std::vector<AiCardOutcome>(request.changes.size(), {"", "stale"})};
    for (const auto& row : request.changes) {
      if (row.kind == "edit" && source->content != request.before) {
        approval.release_unused();
        throw std::invalid_argument("The reviewed text must match the saved source.");
      }
    }
    const auto assignment_id = holder::identity::uuid_v4();
    auto steps = json::array();
    for (const auto& change : request.changes)
      steps.push_back(change.kind);
    receipt = {
        {"assignment_id", assignment_id},
        {"steps", std::move(steps)},
        {"run_id", run_id},
        {"project_id", project},
        {"thread_id", request.thread_id},
        {"assistant", assistant},
        {"approved_by", review::local_approver()},
        {"approved_at", support::now_epoch_seconds()},
        {"source_revision", request.source_revision},
        {"cards", {{"source", snapshot(*source)}}},
        {"items", json::array()}
    };
    approval.start_assignment(project, assignment_id, receipt);
  }
  bool locked = false;
  if (undo)
    undo_plan(core, request, approval, receipt);
  else if (!receipt.contains("undo_at"))
    locked = apply_plan(core, request, approval, receipt);
  AiCardDecisionResponse result{true, {}};
  for (const auto& item : receipt.at("items")) {
    const auto status = receipt.contains("undo_at") && confirmed(item)
                            ? item.value("undo", std::string("undo_pending"))
                            : item.at("status").get<std::string>();
    result.data.push_back({item.at("card_id").get<std::string>(), status});
  }
  if (locked) result.data.push_back({"", "locked"});
  result.data.resize(request.changes.size(), {"", "not_attempted"});
  return result;
}

} // namespace holder::api
