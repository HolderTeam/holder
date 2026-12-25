#include "app/Bootstrap.h"

#include "git/GitOps.h"
#include "model/GitLockedError.h"
#include "platform/Paths.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/StartupRecovery.h"

#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <spdlog/spdlog.h>

#include <filesystem>

namespace holder::app {

std::string generate_uuid_v4() {
  boost::uuids::random_generator gen;
  return boost::uuids::to_string(gen());
}

void recover_existing_projects(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const holder::core::Paths& paths,
    bool require_durable_manifest
) {
  if (!holder::project::ProjectRepo(db).list().empty()) return;
  const auto roots = holder::core::ProjectRegistry(paths.project_registry_path())
                         .discover_roots(holder::core::default_projects_root());
  holder::project::recover_project_roots(
      db,
      fts,
      roots,
      generate_uuid_v4,
      require_durable_manifest
  );
}

std::optional<holder::model::Project> bootstrap_default_home_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts
) {
  const auto home = holder::project::ensure_default_project(
      db,
      generate_uuid_v4,
      holder::core::default_projects_root(),
      fts
  );
  if (home.has_value()) {
    spdlog::info("Bootstrapped default Home project ({})", home->project_id);
  }
  return home;
}

void backfill_project_manifests(holder::platform::Db& db) {
  for (const auto& project : holder::project::ProjectRepo(db).list()) {
    holder::git::RealGitOps git;
    auto operation = git.lock_operation(project.root_path);
    if (std::filesystem::exists(
            std::filesystem::path(project.root_path) / holder::project::kPendingRecoveryPath
        ) ||
        holder::project::has_project_manifest(project.root_path))
      continue;
    // It can wait for the next start: a locked project must not stop the daemon.
    try {
      holder::project::write_project_manifest(git, project);
      git.commit("Add durable project metadata");
      spdlog::info("Added durable project metadata: {}", project.root_path);
    } catch (const holder::model::GitLockedError& error) {
      spdlog::warn("Skipping project metadata for a locked project: {}", error.what());
    }
  }
}

} // namespace holder::app
