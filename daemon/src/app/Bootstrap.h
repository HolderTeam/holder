#pragma once

#include "model/Project.h"

#include <optional>
#include <string>
#include <vector>

namespace holder::git {
class GitOps;
} // namespace holder::git

namespace holder::index {
class FtsIndexer;
} // namespace holder::index

namespace holder::platform {
class Db;
} // namespace holder::platform

namespace holder::core {
struct Paths;
} // namespace holder::core

namespace holder::privacy {
class SecretStore;
} // namespace holder::privacy

namespace holder::app {

std::string generate_uuid_v4();

// Recover an empty projection from roots still registered for automatic discovery.
void recover_existing_projects(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const holder::core::Paths& paths,
    bool require_durable_manifest
);

// Finishes a Home that has taken in this device's own (home/UseHome.h). Throws if it can't.
void merge_into_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    holder::git::GitOps& git,
    const holder::core::Paths& paths,
    holder::privacy::SecretStore& secret_store,
    const std::string& home
);

// Finishes merging two Homes, if the daemon was stopped while it did. Run it before anything reads
// or syncs a project. Never throws: the next start tries again.
void finish_merging_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    const holder::core::Paths& paths,
    holder::privacy::SecretStore& secret_store
);

// For the list of devices in Home. Never throws.
void name_this_computer(const holder::platform::Db& db);

// Names this computer, as Home may be ready to list it. If no project exists yet, makes Home with
// the contract's welcome card (see ensure_home_project in
// contract/interface/projects/operations.py).
std::optional<holder::model::Project> bootstrap_default_home_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts
);

// The projects whose key was missing when the database was rebuilt (sync/UnreadProject.h).
std::vector<holder::model::Project> unread_projects(holder::platform::Db& db);

// Core reads such a project once its key is back, but not what the daemon keeps of its AI threads
// and dismissed nudges. Does that for those of [projects] that have been read by now. Never throws:
// neither is worth keeping Holder closed for.
void restore_ai_state_of_projects_read(
    holder::platform::Db& db,
    const std::vector<holder::model::Project>& projects
);

// Writes the manifest of each project that has none, skipping a locked project until next time.
void backfill_project_manifests(holder::platform::Db& db);

} // namespace holder::app
