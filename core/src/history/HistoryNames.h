#pragma once

#include "git/GitRepo.h"
#include "model/Project.h"

#include <optional>
#include <string>
#include <vector>

namespace holder::history {

// A commit message for showing to someone who can open the project. Git's own
// history of an encrypted project names a card, file or storage location by its
// ID (project/ProjectSettings.h); this gives it the name it had at that commit,
// or just before one that removed it. An ID nothing is found for stays. Never
// throws.
std::string message_with_names(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& commit_oid,
    const std::vector<std::string>& parent_oids,
    const std::string& message
);

// What a card's, file's or storage location's own file says it is called.
// Nothing when it can't be read.
std::optional<std::string> name_in(
    const holder::model::Project& project,
    const std::string& path,
    const std::string& bytes
);

// What the card, file or storage location [id] was called at a commit. Nothing
// when it isn't there or can't be read.
std::optional<std::string> name_at(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& commit_oid,
    const std::string& id
);

} // namespace holder::history
