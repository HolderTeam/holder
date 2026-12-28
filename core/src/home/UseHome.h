#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <functional>
#include <string>

namespace holder::home {

// Makes a Home that another device made, and that is here with its cards, this device's Home. The
// person asks for this: a project from somebody else could hold a mark too (home/Home.h).
//
// A device makes a Home of its own when it first starts, so there are two. One nobody has used goes
// for good, its folder too: it holds the welcome card, and a list of projects that the other Home
// takes over. [before_removal] is called with it just before, once nothing can stop it but an
// error. Doing it again changes nothing.
//
// Throws std::invalid_argument for a project that isn't a Home, and ConflictError, having changed
// nothing, for a Home that hasn't had its first sync, or when this device's own has been used.
void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const holder::model::Project&)>& before_removal,
    long long now
);

} // namespace holder::home
