#pragma once

#include "git/GitOps.h"
#include "model/Project.h"

#include <string>

namespace holder::project {

inline constexpr const char* kCardTitlesField = "card_titles_in_git_history";

// What a project's people chose for it. It is part of the project (.holder/project.json), so it
// syncs to everyone who has it. Everything is off until somebody turns it on.
struct ProjectSettings {
  // Whether Git's history names cards, files and storage locations by what people call them.
  // Commit messages are never encrypted, so a Git server can read them, even in an encrypted
  // project. Without it, that history has only their IDs.
  bool card_titles_in_git_history = false;

  bool operator==(const ProjectSettings&) const = default;
};

// Throws when the project's settings can't be read, such as without its key.
ProjectSettings read_project_settings(const holder::model::Project& project);

// Saves and commits them. False when they were so already.
bool write_project_settings(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const ProjectSettings& settings
);

// What a commit message calls a card, file or storage location. Every one that names something a
// person wrote goes through here: [name] in a project whose files anyone can read, or whose people
// chose it, and [id] otherwise, also when the settings can't be read.
std::string name_in_git_history(
    const holder::model::Project& project,
    const std::string& name,
    const std::string& id
);

} // namespace holder::project
