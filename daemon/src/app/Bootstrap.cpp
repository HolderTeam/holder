#include "app/Bootstrap.h"

#include "ai/AiNudgeDurability.h"
#include "ai/AiThreadStateDurability.h"
#include "api/Contract.h"
#include "capi/Context.h"
#include "git/GitOps.h"
#include "home/HomeDevices.h"
#include "home/UseHome.h"
#include "platform/Paths.h"
#include "privacy/SecretStore.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/StartupRecovery.h"

#include <boost/asio/ip/host_name.hpp>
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

void merge_into_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    holder::git::GitOps& git,
    const holder::core::Paths& paths,
    holder::privacy::SecretStore& secret_store,
    const std::string& home
) {
  holder_context context{db, fts, &git};
  context.registry_path = paths.project_registry_path();
  context.secret_store = &secret_store;
  holder::contract::use_project_as_home(context, home);
  spdlog::info("Finished merging another Home into {}", home);
}

void finish_merging_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    const holder::core::Paths& paths,
    holder::privacy::SecretStore& secret_store
) {
  holder_context context{db, fts};
  context.registry_path = paths.project_registry_path();
  context.secret_store = &secret_store;
  holder::capi::finish_home_at_start(context);
}

void name_this_computer(const holder::platform::Db& db) {
  try {
    // Without a network's part, such as ".local" on a Mac.
    auto name = boost::asio::ip::host_name();
    name = name.substr(0, name.find('.'));
    // A Mac without a name of its own can be called by its address.
    if (name.find_first_not_of("0123456789") == std::string::npos) name.clear();
    holder::home::name_this_device(db.path().parent_path(), {name, ""});
  } catch (const std::exception& error) {
    spdlog::warn("Can't note what this computer is called: {}", error.what());
  }
}

std::optional<holder::model::Project> bootstrap_default_home_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts
) {
  name_this_computer(db);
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

std::vector<holder::model::Project> unread_projects(holder::platform::Db& db) {
  auto projects = holder::project::ProjectRepo(db).list();
  std::erase_if(projects, [](const auto& project) {
    return !holder::project::is_unread(project.root_path);
  });
  return projects;
}

void restore_ai_state_of_projects_read(
    holder::platform::Db& db,
    const std::vector<holder::model::Project>& projects
) {
  for (const auto& project : projects) {
    if (holder::project::is_unread(project.root_path)) continue;
    try {
      holder::ai::restore_thread_compaction_states(db, project);
      holder::ai::restore_nudge_dismissals(db, project);
    } catch (const std::exception& error) {
      spdlog::warn("Can't restore the AI state of {}: {}", project.project_id, error.what());
    }
  }
}

void backfill_project_manifests(holder::platform::Db& db) {
  for (const auto& project : holder::project::ProjectRepo(db).list()) {
    // It can wait for the next start: one bad project must not stop the daemon.
    try {
      holder::git::RealGitOps git;
      auto operation = git.lock_operation(project.root_path);
      if (std::filesystem::exists(
              std::filesystem::path(project.root_path) / holder::project::kPendingRecoveryPath
          ) ||
          holder::project::has_project_manifest(project.root_path))
        continue;
      holder::project::write_project_manifest(git, project);
      git.commit("Add durable project metadata");
      spdlog::info("Added durable project metadata: {}", project.root_path);
    } catch (const std::exception& error) {
      spdlog::warn("Skipping metadata for project {}: {}", project.project_id, error.what());
    }
  }
}

} // namespace holder::app
