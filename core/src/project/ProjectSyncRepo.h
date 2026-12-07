#pragma once

#include "model/ProjectSyncState.h"
#include "platform/Db.h"

#include <optional>
#include <string>

namespace holder::project {

struct ProjectSyncActivityUpdate {
  int uncommitted_changes_count = 0;
  int unpushed_commits_count = 0;
  long long updated_at = 0;
};

class ProjectSyncRepo {
 public:
  explicit ProjectSyncRepo(holder::platform::Db& db);

  std::optional<holder::model::ProjectSyncState> get(const std::string& project_id) const;

  // A successful push clears the last sync error, unless it didn't reach the remote
  // (reached_remote false: a branch without commits has nothing to send), when an earlier
  // error such as a refused pull still stands.
  void record_push_result(
      const std::string& project_id,
      const std::string& status,
      bool success,
      const std::optional<std::string>& error_message,
      long long now,
      bool reached_remote = true
  );
  // A successful pull whose changes are not empty also becomes the project's last pull changes.
  // Pulls that change nothing leave the previous ones in place.
  void record_pull_result(
      const std::string& project_id,
      const std::string& status,
      bool success,
      const std::optional<std::string>& error_message,
      long long now,
      const holder::model::PullChanges* changes = nullptr
  );
  void update_activity_counts(
      const std::string& project_id,
      const ProjectSyncActivityUpdate& update
  );
  void remove(const std::string& project_id);
  // Forgets what the last remote said, for a project whose remote changed: its push and pull
  // times and statuses, the last error and the retry back-off. The new remote hasn't been
  // reached yet. The local change counts and the last pull's changes, which describe this
  // project's own cards, stay.
  void forget_remote(const std::string& project_id, long long now);

 private:
  void ensure_table();
  void upsert(const holder::model::ProjectSyncState& state);

  holder::platform::Db& db_;
};

} // namespace holder::project
