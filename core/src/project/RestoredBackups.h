#pragma once

#include "model/Project.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

// Which backups were put in a project. A backup is like a device that has been away: with the
// commits it belongs to, its cards can later be compared with the project they came from.
namespace holder::project {

// On this device only. The restored cards sync like any others.
inline constexpr const char* kRestoredBackupsPath = ".git/holder-restored-backups.json";

struct RestoredBackup {
  std::string id; // Of the backup's contents, so that the same one is recognised.
  std::string project_id; // The project it was made from.
  std::optional<std::string> commit; // That project's, as in RecoverySnapshotPage.
  std::optional<std::string> synced_commit;
  // The cards that have another ID here than they had there.
  std::map<std::string, std::string> new_ids;
};

// Empty, with a warning in the log, if the note can't be read.
std::vector<RestoredBackup> restored_backups(const holder::model::Project& project);
// Replaces an earlier note about the same backup.
void note_restored_backup(const holder::model::Project& project, const RestoredBackup& backup);

} // namespace holder::project
