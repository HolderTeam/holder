#pragma once

// Not part of ProjectManifest.h, which the daemon includes: it can have another version of the JSON
// library in its path.

#include "git/GitOps.h"
#include "model/Project.h"

#include <nlohmann/json_fwd.hpp>

namespace holder::project {

// The manifest of a project here, decrypted, and the same written and staged again. For what the
// project's people chose (project/ProjectSettings.h).
nlohmann::json read_manifest_body(const holder::model::Project& project);
void write_manifest_body(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const nlohmann::json& body
);

} // namespace holder::project
