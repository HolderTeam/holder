#pragma once

#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

namespace holder::sync {

// Reads a project that was left unread when the database was rebuilt (project/ProjectManifest.h):
// its name, settings and cards. Does nothing for any other. Throws while its key is missing or the
// keyring can't be used, and leaves it unread.
void read_unread_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const holder::model::Project& project
);

// The same for every project here. Those that still can't be read stay as they are.
void read_unread_projects(holder::platform::Db& db, holder::index::FtsIndexer* fts);

} // namespace holder::sync
