#pragma once

#include "git/GitOps.h"
#include "git/PushResult.h"
#include "index/FtsIndexer.h"
#include "model/ProjectSyncState.h"
#include "platform/Db.h"

#include <functional>
#include <optional>
#include <string>

namespace holder::sync {

enum class PullPhaseStatus {
  NotAttempted,
  Succeeded,
  RemoteUnset,
  Failed,
};

const char* pull_phase_status_name(PullPhaseStatus status);

struct PullPhaseResult {
  bool attempted = false;
  PullPhaseStatus status = PullPhaseStatus::NotAttempted;
  int conflicts_resolved = 0;
  // Live cards a pulled change left hidden (their parent missing or trashed), made reachable
  // again by CardStore::repair_hierarchy after the index was rebuilt.
  int hidden_cards_repaired = 0;
  // What the pull changed to bring the two devices' versions together. Empty when the pull
  // failed, unless an earlier pull of the same sync changed something. That is also recorded as
  // the project's last pull changes.
  holder::model::PullChanges changes;
  std::optional<std::string> error_message;
};

struct PushPhaseResult {
  bool attempted = false;
  holder::git::PushStatus status = holder::git::PushStatus::UnknownError;
  int ahead_count = 0;
  int behind_count = 0;
  std::optional<std::string> local_head_commit;
  std::optional<std::string> error_message;
};

struct ProjectSyncRequest {
  bool pull = true;
  bool push = false;
  // Keeps legacy scheduled-sync behavior available to existing callers. Forced sync callers
  // should leave this false so a failed pull cannot be followed by a push.
  bool push_after_failed_pull = false;
  std::string branch;
  bool set_upstream = true;
  long long now = 0;
  // For a sync that comes round by itself: a pull that brings nothing may leave the index as it
  // is (sync/IndexFreshness.h). Somebody who asks for a sync gets it rebuilt.
  bool may_keep_index = false;
  // Called with the project's ID once a Home that is taking in this device's own has been fetched
  // (home/FollowHome.h), without any lock held. It calls use_home, and the project then syncs
  // again. Without it, that waits for the next start.
  std::function<void(const std::string& project_id)> finish_home = {};
};

struct ProjectSyncResult {
  std::string project_id;
  std::optional<std::string> remote_url;
  PullPhaseResult pull;
  PushPhaseResult push;

  bool succeeded() const;
};

// Runs one serialized project operation. A pull reconciles the SQLite index before it is
// considered successful, unless [may_keep_index] finds nothing to do. When both phases are
// requested, push is skipped unless pull succeeds. Expected Git failures are returned and recorded
// rather than thrown; invalid projects and database failures still throw.
ProjectSyncResult run_project_sync(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const ProjectSyncRequest& request
);

} // namespace holder::sync
