#include "sync/UnreadProject.h"

#include "git/RepoLocks.h"
#include "platform/PathText.h"
#include "privacy/ProjectKeyScope.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "sync/PullConflictResolution.h"

#include <spdlog/spdlog.h>

#include <exception>
#include <mutex>
#include <stdexcept>

namespace holder::sync {

void read_unread_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const holder::model::Project& project
) {
  if (!holder::project::is_unread(path_from_utf8(project.root_path))) return;
  const auto mutex = holder::git::repo_mutex_for(path_from_utf8(project.root_path));
  const std::lock_guard lock(*mutex);
  // Someone else may have read it meanwhile.
  if (!holder::project::is_unread(path_from_utf8(project.root_path))) return;
  const holder::privacy::ProjectKeyScope keys;
  const auto found = holder::project::read_project_manifest(path_from_utf8(project.root_path));
  if (found.project_id != project.project_id)
    throw std::runtime_error("another project is in the folder: " + project.root_path);
  reconcile_index_after_pull(db, fts, project);
  holder::project::ProjectRepo projects(db);
  projects.update_times(project.project_id, found.created_at, found.updated_at);
  if (!project.git_remote_url && found.git_remote_url)
    projects.update_git_remote(project.project_id, found.git_remote_url, found.updated_at);
  // Last: stopped before this, it is only read again.
  holder::project::clear_unread(path_from_utf8(project.root_path));
  spdlog::info("Project {} can be read again", project.project_id);
}

void read_unread_projects(holder::platform::Db& db, holder::index::FtsIndexer* fts) {
  for (const auto& project : holder::project::ProjectRepo(db).list()) {
    try {
      read_unread_project(db, fts, project);
    } catch (const std::exception& error) {
      spdlog::warn("Project {} can't be read yet: {}", project.project_id, error.what());
    }
  }
}

} // namespace holder::sync
