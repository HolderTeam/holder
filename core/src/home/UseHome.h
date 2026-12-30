#pragma once

#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <functional>
#include <optional>
#include <string>

namespace holder::home {

// Makes a Home that another device made, and that is here with its cards, this device's Home. The
// person asks for this: a project from somebody else could hold a mark too (home/Home.h).
//
// A device makes a Home of its own when it first starts, so there are two. The chosen one takes
// over its list of projects, and everything the person put in it (home/MergeHome.h). One nobody has
// used goes for good, its folder too. The folder of one that was used stays, with its history, but
// no project here uses it. That also goes for one whose key is gone from this device, wherever it
// synced: what can still be read of its cards moves (save_indexed_cards_into), and its folder keeps
// the rest in case the key turns up. [before_removal] is called with the project just before it
// goes, once nothing can stop it but an error. Doing it again changes nothing.
//
// Throws std::invalid_argument for a project that isn't a Home, and ConflictError, having changed
// nothing, for a Home that hasn't had its first sync, or when this device's own syncs somewhere
// already, or has files Holder doesn't know.
void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const holder::model::Project&)>& before_removal,
    long long now
);

// The Home that was taking in another when Holder was stopped, if there is one. Give it to use_home
// at startup, before anything reads or syncs it: some cards are in both.
std::optional<std::string> home_to_finish(holder::platform::Db& db);

} // namespace holder::home
