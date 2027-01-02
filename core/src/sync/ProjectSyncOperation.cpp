#include "sync/ProjectSyncOperation.h"
#include "platform/PathText.h"
#include "sync/IndexFreshness.h"

#include "ai/AiMessageFile.h"
#include "card/CardMutation.h"
#include "card/CardStore.h"
#include "git/GitRepo.h"
#include "git/InterruptedPull.h"
#include "git/RepoLocks.h"
#include "git/RepoSyncMetrics.h"
#include "history/FirstPush.h"
#include "home/FollowHome.h"
#include "home/Home.h"
#include "home/MergeHome.h"
#include "home/ProjectList.h"
#include "home/RestoredProject.h"
#include "home/UseHome.h"
#include "privacy/ProjectKeyScope.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "project/Rebuilder.h"
#include "sync/PullConflictResolution.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace holder::sync {
namespace {

// Where a fetch or push to origin will go, read under the project's lock just after setting it:
// the transfer is bound to this. Git's insteadOf rewrites apply, so a mirror rule isn't mistaken
// for a changed remote. An adapter that can't tell is bound to the configured address.
std::string bound_destination(holder::git::GitOps& git, const std::string& configured) {
  return git.effective_remote_url("origin").value_or(configured);
}

bool push_succeeded(holder::git::PushStatus status) {
  return status == holder::git::PushStatus::Pushed || status == holder::git::PushStatus::UpToDate;
}

std::optional<std::string> nonempty(const std::string& value) {
  return value.empty() ? std::optional<std::string>{} : std::optional<std::string>{value};
}

void refresh_activity_best_effort(
    holder::platform::Db& db,
    const holder::model::Project& project,
    long long now
) {
  try {
    const auto metrics =
        holder::git::inspect_repo_sync_metrics(path_from_utf8(project.root_path), "origin");
    holder::project::ProjectSyncRepo(db).update_activity_counts(
        project.project_id,
        {.uncommitted_changes_count = metrics.uncommitted_changes_count,
         .unpushed_commits_count = metrics.unpushed_commits_count,
         .updated_at = now}
    );
  } catch (const std::exception&) {
    // Metrics are advisory. The phase result and its durable status remain authoritative.
  }
}

// Anything can arrive in a pull: a parent card trashed by an older client, or its file removed by
// hand. Make such hidden cards reachable again. Best effort: a pull that succeeded stays
// successful, and a locked encrypted project is repaired on a later pull or an explicit repair.
int repair_hierarchy_after_pull(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const holder::model::Project& project,
    long long now
) {
  try {
    // Repair can rewrite and commit card files. Wait for a clean tree so an
    // externally edited or untracked card stays under the user's control.
    if (holder::git::inspect_repo_sync_metrics(path_from_utf8(project.root_path), "origin")
            .uncommitted_changes_count != 0) {
      return 0;
    }
    const auto plan = holder::card::CardStore(db, fts).repair_hierarchy(project.project_id, now);
    return static_cast<int>(plan.moved_card_ids.size());
  } catch (const std::exception& ex) {
    spdlog::warn("hierarchy repair after pull failed for {}: {}", project.project_id, ex.what());
    return 0;
  }
}

} // namespace

const char* pull_phase_status_name(PullPhaseStatus status) {
  switch (status) {
  case PullPhaseStatus::NotAttempted:
    return "not_attempted";
  case PullPhaseStatus::Succeeded:
    return "succeeded";
  case PullPhaseStatus::RemoteUnset:
    return "remote_unset";
  case PullPhaseStatus::Failed:
  default:
    return "failed";
  }
}

bool ProjectSyncResult::succeeded() const {
  if (pull.attempted && pull.status != PullPhaseStatus::Succeeded) return false;
  if (push.attempted && !push_succeeded(push.status)) return false;
  return pull.attempted || push.attempted;
}

namespace {

holder::model::PullChanges with_earlier(
    holder::model::PullChanges changes,
    const holder::model::PullChanges& earlier
) {
  const auto add = [](auto& ids, const auto& more) {
    for (const auto& id : more)
      if (std::ranges::find(ids, id) == ids.end()) ids.push_back(id);
  };
  add(changes.merged_card_ids, earlier.merged_card_ids);
  add(changes.kept_out_of_trash_card_ids, earlier.kept_out_of_trash_card_ids);
  add(changes.restored_from_trash_card_ids, earlier.restored_from_trash_card_ids);
  add(changes.conflict_copy_ids, earlier.conflict_copy_ids);
  changes.hidden_cards_repaired += earlier.hidden_cards_repaired;
  changes.clashes.insert(changes.clashes.begin(), earlier.clashes.begin(), earlier.clashes.end());
  return changes;
}

// [earlier]: what a pull before this one changed in the same sync, recorded with this one's.
ProjectSyncResult sync_once(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const ProjectSyncRequest& wanted,
    const holder::model::PullChanges& earlier = {}
) {
  auto request = wanted;
  if (project_id.empty()) throw std::invalid_argument("project_id must not be empty");
  if (!request.pull && !request.push) {
    throw std::invalid_argument("project sync must request pull, push, or both");
  }
  // Every card is read, so ask the keyring for the project's key once, not once per file. The
  // API's callers hold a scope already; the daemon's background syncs don't.
  const holder::privacy::ProjectKeyScope project_keys;

  holder::project::ProjectRepo projects(db);
  const auto initial = projects.get(project_id);
  if (!initial.has_value()) throw std::runtime_error("project not found: " + project_id);

  // The project's lock is held only while this sync changes the repository or reads it for a
  // decision, never across the network: fetch and push run under the adapter's own lock, so
  // the user's saves to this project don't wait for the connection. Each locked step first
  // checks the project is still where the sync found it, and still has the remote it started
  // with: a remote changed meanwhile ends the sync, so it can't point Git back at the old one
  // or record the old one's outcome as the new one's history.
  const auto root = initial->root_path;
  // Two syncs of this project never overlap: their fetches would race on refs/remotes.
  const auto sync_mutex = holder::git::sync_mutex_for(path_from_utf8(root));
  const std::lock_guard<std::mutex> one_sync_at_a_time(*sync_mutex);
  std::optional<std::optional<std::string>> started_remote;
  // Under the project's lock: the project as it is now, still in the same place.
  const auto lock_project = [&](const auto& step) {
    auto operation = git.lock_operation(path_from_utf8(root));
    const auto now_project = projects.get(project_id);
    if (!now_project.has_value()) throw std::runtime_error("project not found: " + project_id);
    if (now_project->root_path != root) {
      throw std::runtime_error("project root changed while waiting for sync: " + project_id);
    }
    return step(*now_project);
  };
  const auto locked = [&](const auto& step) {
    return lock_project([&](const holder::model::Project& now_project) {
      if (started_remote && now_project.git_remote_url != *started_remote)
        throw holder::git::RemoteChangedError();
      return step();
    });
  };
  // A result is recorded only while the remote is still the one it came from.
  const auto record = [&](const auto& step) {
    lock_project([&](const holder::model::Project& now_project) {
      if (started_remote && now_project.git_remote_url != *started_remote) return;
      step();
    });
  };
  auto current = locked([&] {
    return projects.get(project_id);
  });
  started_remote = current->git_remote_url;

  const auto& project = *current;
  // What it has can't be sent before it has the real history.
  if (holder::home::is_to_become_real(project)) request.pull = true;
  holder::project::ProjectSyncRepo sync(db);
  ProjectSyncResult result;
  result.project_id = project.project_id;
  result.remote_url = project.git_remote_url;
  result.pull.attempted = request.pull;

  const std::string remote_error = "Remote URL is not configured.";
  // Recorded like any other result: a remote added since the check above gets no stale error.
  if (!project.git_remote_url.has_value() || project.git_remote_url->empty()) {
    if (request.pull) {
      result.pull.status = PullPhaseStatus::RemoteUnset;
      result.pull.error_message = remote_error;
      record([&] {
        sync.record_pull_result(
            project_id,
            pull_phase_status_name(result.pull.status),
            false,
            result.pull.error_message,
            request.now
        );
      });
    } else {
      result.push.attempted = true;
      result.push.status = holder::git::PushStatus::RemoteUnset;
      result.push.error_message = remote_error;
      record([&] {
        sync.record_push_result(
            project_id,
            holder::git::push_status_name(result.push.status),
            false,
            result.push.error_message,
            request.now
        );
      });
    }
    return result;
  }

  // An earlier pull that was interrupted is undone before this one, or a push, builds on it.
  const bool encrypted = project.privacy_mode == "encrypted_git";
  bool shared = true;
  const auto open_project = [&] {
    holder::git::undo_interrupted_pull(path_from_utf8(project.root_path));
    if (holder::card::CardMutation::pending(path_from_utf8(project.root_path)))
      holder::store::Rebuilder(db, fts).rebuild_project(project);
    git.open_or_init(path_from_utf8(project.root_path));
    // Before a fetch, which can wipe the traces of an earlier remote.
    shared = !encrypted || holder::history::may_be_shared(path_from_utf8(project.root_path));
    git.set_remote("origin", *project.git_remote_url);
  };

  const auto update_translations = [&] {
    // One that is waiting to take in this device's own Home can't be read into the database yet.
    if (holder::home::is_taking_in(project) || holder::home::has_cards_restored_here(db, project))
      return;
    if (!encrypted || !holder::history::point_translations_at_new_commits(git, project)) return;
    holder::store::Rebuilder(db, fts).rebuild_project(project);
    holder::history::forget_replaced_commits(project);
  };

  bool allow_push_after_pull_failure = request.push_after_failed_pull;
  if (request.pull) {
    const auto record_pull_failure = [&](const std::exception& ex) {
      result.pull.status = PullPhaseStatus::Failed;
      result.pull.changes = {};
      result.pull.error_message = ex.what();
      record([&] {
        sync.record_pull_result(
            project_id,
            pull_phase_status_name(result.pull.status),
            false,
            result.pull.error_message,
            request.now
        );
      });
    };
    try {
      const auto destination = locked([&] {
        if (holder::home::is_copying(project)) {
          allow_push_after_pull_failure = false;
          throw std::runtime_error("The Home this device had hasn't been moved here yet.");
        }
        open_project();
        return bound_destination(git, *project.git_remote_url);
      });
      {
        // Network: objects and refs/remotes only, so cards can be saved meanwhile.
        const auto adapter = git.lock_adapter();
        // Bound to the address checked above, so a remote changed meanwhile can't redirect it.
        git.fetch_remote_from("origin", destination);
      }
      locked([&] {
        if (holder::home::is_to_become_real(project)) {
          // Not before it has the real history: its own is another one.
          allow_push_after_pull_failure = false;
          holder::home::become_real(db, fts, git, project, request.now);
          current = projects.get(project_id);
          shared = true;
        }
        // A card saved during the fetch leaves the branch ahead of what was fetched: that is
        // "local already ahead" or, if the remote moved too, the diverged merge below. Either
        // way the saved commit is kept.
        const auto before = checked_out_commit(project);
        try {
          check_recovery_remote(git, project);
          if (!shared) {
            holder::ai::encrypt_plain_ai_messages(git, project);
            holder::history::clean_before_first_pull(project);
          }
          git.pull_fetched_ff_only("origin");
        } catch (const holder::git::NonFastForwardPullError& diverged) {
          allow_push_after_pull_failure = false;
          resolve_pull_conflicts(
              db,
              fts,
              project,
              git,
              diverged,
              request.now,
              &result.pull.conflicts_resolved,
              &result.pull.changes
          );
        }
        // A failed rebuild or recovery completion needs attention before we can
        // report a push or replace the recorded pull error.
        allow_push_after_pull_failure = false;
        // The database can't have a card twice, so this Home isn't read until this device's own
        // has become part of it.
        holder::home::take_in_what_is_here(db, project);
        const bool taking_in = holder::home::is_taking_in(project) ||
                               holder::home::has_cards_restored_here(db, project);
        if (taking_in || holder::home::shares_cards_with_own_home(db, project)) {
          holder::git::forget_pull(path_from_utf8(project.root_path));
          if (!taking_in)
            throw std::runtime_error(
                "This Home has the cards of the Home on this device. It opens once that one has "
                "synced."
            );
        } else if (!request.may_keep_index || !index_is_fresh(db, project, before, request.now)) {
          forget_index_rebuilt(db, project);
          reconcile_index_after_pull(db, fts, project);
          note_index_rebuilt(db, project, request.now);
        }
        complete_recovery_manifest(db, git, project, request.now);
        if (!taking_in) {
          update_translations();
          result.pull.hidden_cards_repaired =
              repair_hierarchy_after_pull(db, fts, project, request.now);
        }
        result.pull.changes.hidden_cards_repaired = result.pull.hidden_cards_repaired;
        result.pull.status = PullPhaseStatus::Succeeded;
        // One that changes nothing leaves what is recorded.
        const auto changes = result.pull.changes.empty()
                                 ? result.pull.changes
                                 : with_earlier(result.pull.changes, earlier);
        sync.record_pull_result(
            project_id,
            pull_phase_status_name(result.pull.status),
            true,
            std::nullopt,
            request.now,
            &changes
        );
      });
    } catch (const holder::git::TransferStoppedError& stopped) {
      // Not recorded: it's no reason to show an error or wait longer before the next sync.
      allow_push_after_pull_failure = false;
      result.pull.status = PullPhaseStatus::Failed;
      result.pull.error_message = stopped.what();
    } catch (const holder::git::PullBlockedByLocalChanges& ex) {
      allow_push_after_pull_failure = false;
      record_pull_failure(ex);
    } catch (const std::exception& ex) {
      record_pull_failure(ex);
    }
    lock_project([&](const holder::model::Project&) {
      refresh_activity_best_effort(db, project, request.now);
    });
  }

  // Home may have brought news of other projects. What this device adds goes with the push below.
  if (result.pull.status == PullPhaseStatus::Succeeded && holder::home::is_home(project)) {
    holder::home::settle_project_list(db, git, request.now);
    holder::home::follow_home(db, git, project, request.now);
  }

  if (request.push && (!request.pull || result.pull.status == PullPhaseStatus::Succeeded ||
                       allow_push_after_pull_failure)) {
    result.push.attempted = true;
    try {
      const auto destination = locked([&] {
        open_project();
        if (project.privacy_mode == "encrypted_git") {
          holder::ai::encrypt_plain_ai_messages(git, project);
          holder::history::clean_before_first_push(project);
          update_translations();
          holder::privacy::assert_encryption_push_safe(project.root_path);
        }
        return bound_destination(git, *project.git_remote_url);
      });
      // Network: sends the branch as it is when the push starts. A card saved meanwhile is a
      // later commit, which the next sync pushes.
      const auto push = [&] {
        const auto adapter = git.lock_adapter();
        // Bound to the address checked above, so a remote changed meanwhile can't redirect it.
        return git.push_branch_to("origin", destination, request.branch, request.set_upstream);
      }();
      result.push.status = push.status;
      result.push.ahead_count = push.ahead_count;
      result.push.behind_count = push.behind_count;
      result.push.local_head_commit = nonempty(push.local_head_commit);
      result.push.error_message = nonempty(push.error_message);
      record([&] {
        sync.record_push_result(
            project_id,
            holder::git::push_status_name(push.status),
            push_succeeded(push.status),
            result.push.error_message,
            request.now,
            // A branch without commits is "up to date" without contacting the remote.
            !push.local_head_commit.empty()
        );
      });
    } catch (const holder::git::TransferStoppedError& stopped) {
      result.push.status = holder::git::PushStatus::UnknownError;
      result.push.error_message = stopped.what();
    } catch (const std::exception& ex) {
      result.push.status = holder::git::PushStatus::UnknownError;
      result.push.error_message = ex.what();
      record([&] {
        sync.record_push_result(
            project_id,
            holder::git::push_status_name(result.push.status),
            false,
            result.push.error_message,
            request.now
        );
      });
    }
    lock_project([&](const holder::model::Project&) {
      refresh_activity_best_effort(db, project, request.now);
    });
  }

  return result;
}

// Syncs again as part of the same sync, and reports what both pulls changed.
ProjectSyncResult sync_again(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const ProjectSyncRequest& request,
    const PullPhaseResult& before
) {
  auto result = sync_once(db, fts, git, project_id, request, before.changes);
  result.pull.conflicts_resolved += before.conflicts_resolved;
  result.pull.hidden_cards_repaired += before.hidden_cards_repaired;
  result.pull.changes = with_earlier(std::move(result.pull.changes), before.changes);
  return result;
}

// Two Homes that became one may have listed the project at different addresses. The listed one is
// used if it works, and gets what is at the other. If it's gone, the one that works is listed.
ProjectSyncResult sync_every_address(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const ProjectSyncRequest& request
) {
  auto result = sync_once(db, fts, git, project_id, request);
  if (!request.pull) return result;
  const auto probe = [&](const std::string& address) {
    const auto adapter = git.lock_adapter();
    return git.probe_remote_url(address).status;
  };
  const auto never_works = [](holder::git::RemoteProbeStatus status) {
    return status == holder::git::RemoteProbeStatus::NotFound ||
           status == holder::git::RemoteProbeStatus::InvalidRemoteUrl;
  };
  try {
    // There and back for each of two, which is more than there will ever be.
    for (int step = 0; step < 4; ++step) {
      const bool pulled = result.pull.status == PullPhaseStatus::Succeeded;
      const auto other =
          holder::home::other_address(db, git, project_id, step == 0 && !pulled, request.now);
      if (!other) break;
      const auto status = probe(other->address);
      if (status == holder::git::RemoteProbeStatus::Reachable) {
        const bool moved =
            other->listed
                ? holder::home::use_listed_address(db, git, project_id, *other, request.now)
                : holder::home::visit_other_address(db, git, project_id, *other, request.now);
        if (!moved) break;
        result = sync_again(db, fts, git, project_id, request, result.pull);
        if (!other->listed) continue;
        // Only this device may have what it brought, until that is sent. If it isn't yet, the
        // other address stays noted, and a later sync goes there again.
        const bool sent = result.pull.status == PullPhaseStatus::Succeeded &&
                          (result.push.status == holder::git::PushStatus::Pushed ||
                           result.push.status == holder::git::PushStatus::UpToDate);
        if (!sent) break;
        if (pulled)
          holder::home::brought_from_other_address(db, git, project_id, *other, request.now);
      } else if (other->listed && pulled && never_works(status)) {
        holder::home::list_address_here(db, git, project_id, *other, request.now);
        break;
      } else if (other->listed) {
        break; // Offline, for example. Until it answers, the project stays where it is.
      }
    }
  } catch (const std::exception& error) {
    spdlog::warn("Can't look for project {} elsewhere yet: {}", project_id, error.what());
  }
  return result;
}

} // namespace

ProjectSyncResult run_project_sync(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const ProjectSyncRequest& request
) {
  // Not one that was only joined: until the app makes that one Home, the person can still cancel.
  const auto is_merging = [&] {
    const auto project = holder::project::ProjectRepo(db).get(project_id);
    return project && holder::home::is_taking_in(*project) &&
           holder::home::home_to_finish(db) == project_id;
  };
  // One that was stopped has to be done before the next pull. Any other tries again after it.
  if (request.finish_home && is_merging()) {
    try {
      request.finish_home(project_id);
    } catch (const std::exception& error) {
      spdlog::warn("Can't finish merging Home before it syncs: {}", error.what());
    }
  }
  auto result = sync_every_address(db, fts, git, project_id, request);
  if (!request.finish_home || result.pull.status != PullPhaseStatus::Succeeded || !is_merging())
    return result;
  try {
    request.finish_home(project_id);
  } catch (const std::exception& error) {
    result.pull.status = PullPhaseStatus::Failed;
    result.pull.error_message = error.what();
    holder::project::ProjectSyncRepo(db).record_pull_result(
        project_id,
        pull_phase_status_name(result.pull.status),
        false,
        result.pull.error_message,
        request.now
    );
    return result;
  }
  // This device's changes may have gone in where that Home was a while ago. A pull brings the rest.
  return sync_again(db, fts, git, project_id, request, result.pull);
}

} // namespace holder::sync
