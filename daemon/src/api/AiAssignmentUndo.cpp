#include "api/AiCardReview.h"

#include "api/AiTagAssignments.h"
#include "api/CardAccess.h"
#include "api/McpCreation.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "card/CardFrontMatter.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "git/GitOps.h"
#include "history/CardHistory.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <set>

namespace holder::api {
namespace {

using holder::core::ParsedCardFile;
using holder::git::GitRepo;
using nlohmann::json;

struct Step {
  json& item;
  std::string kind;
  std::string id;
  AiAssignmentUndoChange result;
  std::string original_body;
  bool original_ai = false;
};

bool eligible(const json& item) {
  const auto& kind = item.at("kind");
  const auto& status = item.at("status");
  return (kind == "create" && status == "created") || (kind == "edit" && status == "updated") ||
         ((kind == "link" || kind == "tag") && status == "added");
}

// Match only exact saves in this receipt. The client cannot supply a card ID,
// tag, replacement text or a new dependency.
std::vector<Step> selection(json& receipt, const AiAssignmentUndoRequest& request) {
  auto& items = receipt.at("items");
  const auto& kinds = receipt.at("steps");
  if (!items.is_array() || !kinds.is_array() || items.size() > kinds.size() || kinds.size() > 16 ||
      request.saves.empty() || request.saves.size() > 16 ||
      request.trash.size() > request.saves.size() ||
      (request.action != "preview" && request.action != "undo") ||
      (request.action == "preview" && (!request.trash.empty() || !request.preview.empty())) ||
      (request.action == "undo" && request.preview.empty()))
    throw std::invalid_argument("Review the selected saves before undoing them.");
  std::set<std::string> saves(request.saves.begin(), request.saves.end());
  std::set<std::string> trash(request.trash.begin(), request.trash.end());
  if (saves.size() != request.saves.size() || trash.size() != request.trash.size())
    throw std::invalid_argument("Select each save once.");
  std::vector<Step> steps;
  for (std::size_t i = 0; i < items.size(); ++i) {
    auto& item = items.at(i);
    if (item.at("kind") != kinds.at(i)) throw std::invalid_argument("Invalid assignment.");
    const auto oid = item.value("commit_oid", "");
    if (!saves.contains(oid)) continue;
    if (oid.size() != 40 || !eligible(item) || !saves.erase(oid))
      throw std::invalid_argument("Only confirmed saves can be undone.");
    if (item.at("kind") == "create") trash.erase(oid);
    steps.push_back(
        {item,
         item.at("kind").get<std::string>(),
         item.at("card_id").get<std::string>(),
         {.commit_oid = oid},
         {}}
    );
  }
  if (!saves.empty() || !trash.empty())
    throw std::invalid_argument("Choose only this assignment's saves and creations.");
  return steps;
}

const holder::model::CardLink* reference(
    const ParsedCardFile& file,
    const std::string& target,
    const std::string& project
) {
  for (const auto& link : file.links)
    if (link.to_type == "card" && link.to_card_id == target && link.kind == "ref" &&
        link.target_project_id.value_or(project) == project)
      return &link;
  return nullptr;
}

bool has_tag(const std::vector<std::string>& tags, const std::string& value) {
  return std::ranges::find(tags, value) != tags.end();
}

bool has_dependents(holder_context& core, const std::string& project, const std::string& id) {
  return !holder::card::CardRepo(core.db).list_children(project, id).empty() ||
         !contract::list_card_attachments(core, project, id).empty();
}

auto backlinks(holder_context& core, const std::string& project, const std::string& id) {
  return contract::list_card_backlinks(
      core,
      project,
      id,
      contract::ListCardBacklinksScope::AllAvailable,
      true
  );
}

// Inspect later operations first. A creation may depend on removing a tag or
// link, but the preview must never add that removal to the selection.
std::string creation_status(
    holder_context& core,
    const std::string& project,
    const Step& step,
    const json& items,
    const std::vector<Step>& steps
) {
  if (has_dependents(core, project, step.id)) return "kept";
  for (const auto& item : items) {
    if (item.at("card_id") != step.id || item.at("kind") == "create" ||
        item.value("undo", "") == "undone" || !eligible(item))
      continue;
    if (std::ranges::none_of(steps, [&](const Step& candidate) {
          return &candidate.item == &item && candidate.result.status == "ready";
        }))
      return "dependent";
  }
  for (const auto& link : backlinks(core, project, step.id)) {
    if (link.source_type != contract::LinkSourceType::Card || link.source_project_id != project ||
        link.kind != "ref")
      return "kept";
    if (std::ranges::none_of(steps, [&](const Step& candidate) {
          return candidate.kind == "link" && candidate.id == link.source_id &&
                 candidate.result.value == step.id && candidate.result.status == "ready";
        })) {
      for (const auto& item : items)
        if (item.at("card_id") == link.source_id && item.value("target_id", "") == step.id &&
            eligible(item) && item.value("undo", "") != "undone")
          return "dependent";
      return "kept";
    }
  }
  return "trash";
}

struct Review {
  holder_context& core;
  const holder::model::Project& project;
  GitRepo& repo;
  const json& items;
  std::vector<Step>& steps;
  AiAssignmentUndo& result;
  std::map<std::string, std::string> revisions;
  std::map<std::string, holder::git::GitHistoryPage> histories;

  std::string inspect(Step& step) {
    const auto& item = step.item;
    const auto undo = item.value("undo", "");
    if (undo == "undone" || undo == "uncertain") return undo;
    const auto& id = step.id;
    const auto& oid = step.result.commit_oid;
    const auto& pid = project.project_id;
    const auto current = review::live_connection_card(core, pid, id);
    if (!current) return "missing";
    step.result.title = current->title;
    revisions[id] = current->revision;
    const auto path = holder::core::card_rel_path(id);
    // Git compares the file, as line endings on disk can differ from its own. Then what Git has is
    // also what the card says now.
    if (!repo.blob_oid_at(result.head_oid, path) || !repo.path_is_clean(path)) return "changed";
    const auto parents = repo.commit_parent_oids(oid);
    if (parents.size() != 1 || repo.blob_oid_at(oid, path) != item.value("revision", ""))
      return "unavailable";
    const auto previous = repo.blob_oid_at(parents.front(), path);
    if (step.kind == "create" ? previous.has_value()
                              : previous != item.value("before_revision", ""))
      return "unavailable";
    // Check that the exact save is in this card's history before interpreting
    // any other version as later work. A rewrite can leave the old object
    // readable while replacing every commit on the current branch.
    if (!histories.contains(id))
      histories.emplace(id, repo.history_for_paths({path}, 128, std::nullopt, 2048));
    const auto& page = histories.at(id);
    const auto original = std::ranges::find(page.commits, oid, &holder::git::GitHistoryCommit::oid);
    if (original == page.commits.end())
      return page.has_more || page.scan_limited ? "history_limit" : "outside_history";

    const auto after = history::read_saved_card(repo, project, id, oid);
    if (step.kind != "create") {
      const auto before = history::read_saved_card(repo, project, id, parents.front());
      if (step.kind == "edit") {
        if (before.body == after.body) return "unavailable";
        if (history::read_saved_card(repo, project, id, result.head_oid).body != after.body)
          return "changed";
        step.original_body = before.body;
        step.original_ai = before.card.title == current->title &&
                           holder::core::written_by_ai(before);
      } else if (step.kind == "tag") {
        for (const auto& tag : after.tags) {
          if (has_tag(before.tags, tag)) continue;
          if (!step.result.value.empty()) return "unavailable";
          step.result.value = tag;
        }
        if (step.result.value.empty()) return "unavailable";
        if (!has_tag(current->removable_tags, step.result.value)) return "changed";
      } else {
        const auto target = item.at("target_id").get<std::string>();
        const auto* added = reference(after, target, pid);
        if (!added || added->label || reference(before, target, pid)) return "unavailable";
        step.result.value = target;
        try {
          step.result.target_title = contract::get_card_metadata(core, pid, target).title;
        } catch (const contract::NotFound&) {
          // A missing destination can still be identified by its recorded ID.
        }
        const auto live = contract::list_card_links(core, pid, id, true);
        if (std::ranges::none_of(live, [&](const auto& link) {
              return link.target_type == contract::LinkTargetType::Card &&
                     link.target_project_id == pid && link.target_id == target &&
                     link.kind == "ref" && !link.label && link.created_at == added->created_at;
            }))
          return "changed";
      }
    }

    // Matching today's value is insufficient if a person removed and then
    // re-added it. Require an unbroken history back to the recorded save.
    for (auto it = page.commits.begin(); it != original; ++it) {
      const auto& commit = *it;
      if (step.kind == "create") {
        if (std::ranges::none_of(items, [&](const auto& other) {
              return other.at("card_id") == id && eligible(other) &&
                     (other.value("commit_oid", "") == commit.oid ||
                      (other.value("undo", "") == "undone" &&
                       other.value("undo_oid", "") == commit.oid));
            }))
          return "changed";
        continue;
      }
      if (!repo.blob_oid_at(commit.oid, path)) return "changed";
      const auto saved = history::read_saved_card(repo, project, id, commit.oid);
      if (step.kind == "edit" && saved.body != after.body) return "changed";
      if (step.kind == "tag" && !has_tag(saved.tags, step.result.value)) return "changed";
      if (step.kind == "link") {
        const auto* link = reference(saved, step.result.value, pid);
        if (!link || link->label ||
            link->created_at != reference(after, step.result.value, pid)->created_at)
          return "changed";
      }
    }
    return step.kind == "create" ? creation_status(core, pid, step, items, steps) : "ready";
  }
};

std::string reverse_step(Review& review, const Step& step) {
  auto& core = review.core;
  const auto& project = review.project.project_id;
  const auto& id = step.id;
  const auto live = review::live_connection_card(core, project, id);
  if (!live) return "missing";
  auto& revision = review.revisions.at(id);
  if (live->revision != revision) return "changed";
  if (step.kind == "create") {
    if (has_dependents(core, project, id) || !backlinks(core, project, id).empty()) return "kept";
    // Every selected outgoing operation must really have been reversed.
    for (const auto& item : review.items)
      if (item.at("card_id") == id && item.at("kind") != "create" && eligible(item) &&
          item.value("undo", "") != "undone")
        return "dependent";
    revision =
        contract::trash_card(core, project, id, contract::TrashCardChildren::Promote).revision;
  } else if (step.kind == "edit") {
    contract::CardUpdate update;
    update.content = step.original_body;
    update.base_revision = revision;
    revision = contract::save_assistant_text(
                   core,
                   project,
                   id,
                   update,
                   review::restored_credit(step.original_ai)
    )
                   .revision;
  } else {
    review::change_connection(core, project, id, {step.kind, step.result.value, ""}, true);
    const auto saved = review::live_connection_card(core, project, id);
    if (!saved) return "uncertain";
    revision = saved->revision;
  }
  return "undone";
}

void confirm(
    Review& review,
    const AiAssignmentUndoRequest& request,
    mcp::Creation& ledger,
    json& receipt
) {
  const bool stale = request.preview != review.result.preview;
  review.result.preview.clear();
  bool requested = false;
  for (auto& step : review.steps) {
    auto& status = step.result.status;
    if (status != "ready" && status != "trash") continue;
    if (stale)
      status = "stale";
    else if (status == "trash" &&
             std::ranges::find(request.trash, step.result.commit_oid) == request.trash.end())
      status = "not_selected";
    else
      requested = true;
  }
  if (!requested) return;

  // Remember exactly which steps the person chose, including skipped work.
  // An unchecked creation is never a pending instruction to move it to Trash.
  receipt["history_undo"] = true;
  receipt["undo_by"] = review::local_approver();
  receipt["undo_at"] = support::now_epoch_seconds();
  for (auto& step : review.steps) {
    const auto& status = step.result.status;
    if (status == "undone" || status == "uncertain" || status == "not_selected") continue;
    step.item["undo"] = (status == "ready" || status == "trash") ? "undo_pending" : status;
  }
  ledger.checkpoint(receipt);

  bool stopped = false;
  for (auto it = review.steps.rbegin(); it != review.steps.rend(); ++it) {
    auto& step = *it;
    auto& status = step.result.status;
    if (status != "ready" && status != "trash") continue;
    if (stopped) {
      status = "not_attempted";
      continue;
    }
    // Don't release the project lock between the fresh preview and these
    // saves. Persist intent first so even a crash after commit cannot replay it.
    auto& item = step.item;
    item["undo"] = "uncertain";
    ledger.checkpoint(receipt);
    try {
      status = review::record_plan_save(review.core, ledger, receipt, item, true, [&] {
        return reverse_step(review, step);
      });
      if (status == "undone") {
        if (!item.contains("undo_oid"))
          status = "uncertain";
        else
          item["undo_revision"] = review.revisions.at(step.id);
      }
    } catch (const contract::RepositoryLocked&) {
      status = "locked";
    } catch (const contract::Error&) {
      status = "uncertain";
    }
    item["undo"] = status;
    ledger.checkpoint(receipt);
    if (status != "undone") stopped = true;
  }
}

} // namespace

AiAssignmentUndoResponse undo_ai_assignment(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    TagAssignments* tag_assignments,
    std::string assignment_id,
    AiAssignmentUndoRequest request
) {
  const auto& project = request.project_id;
  const holder::project::ProjectRepo projects(db);
  const auto initial = projects.get(project);
  if (!initial || initial->project_id != project) throw std::invalid_argument("Unknown project.");
  const auto mutex = holder::git::repo_mutex_for(initial->root_path);
  const std::lock_guard lock(*mutex);
  const auto stored = projects.get(project);
  if (!stored || stored->root_path != initial->root_path || stored->project_id != project)
    throw std::invalid_argument("Project changed. Refresh History.");

  if (tag_assignments && tag_assignments->active(assignment_id))
    throw std::invalid_argument("Stop this assignment before undoing its changes.");
  mcp::Creation ledger(db.path().parent_path() / "assistant-approvals.db", project, assignment_id);
  auto receipt = ledger.previous()->at("receipt");
  const auto approver = review::local_approver();
  if (receipt.at("approved_by") != approver)
    throw std::invalid_argument("Only the local profile that approved this assignment can undo it."
    );
  auto steps = selection(receipt, request);
  std::optional<holder::index::FtsIndexer> own_fts;
  holder::git::RealGitOps local_git;
  holder_context core(db, fts ? *fts : own_fts.emplace(db), git_ops ? git_ops : &local_git);
  GitRepo repo;
  repo.open_existing(stored->root_path);
  AiAssignmentUndo result;
  result.head_oid = repo.head_oid().value_or("");
  Review review{core, *stored, repo, receipt.at("items"), steps, result, {}, {}};
  json state = json::array({project, assignment_id, approver, result.head_oid});
  for (auto it = steps.rbegin(); it != steps.rend(); ++it) {
    try {
      it->result.status = review.inspect(*it);
    } catch (const std::exception&) {
      // Missing objects, unavailable keys and malformed snapshots never
      // license a write, or fall back to the current version.
      it->result.status = "unavailable";
    }
    state.push_back({it->result.commit_oid, it->result.status});
  }
  // This fingerprint guards against stale confirmations. It grants no
  // access. Every confirmation independently repeats all the checks above.
  result.preview = GitRepo::blob_id(state.dump());
  if (request.action == "undo") confirm(review, request, ledger, receipt);
  for (auto& step : steps)
    result.changes.push_back(std::move(step.result));
  return {true, std::move(result)};
}

} // namespace holder::api
