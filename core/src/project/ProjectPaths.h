#pragma once

#include "model/Project.h"

#include <filesystem>
#include <string>
#include <vector>

namespace holder::core {

std::string slugify(const std::string& input);

// The nearest thing to a project's name that its folder says: "family-recipes" is "Family Recipes".
std::string name_from_folder(const std::filesystem::path& root);

std::string unique_project_root(
    const std::filesystem::path& base_root,
    const std::string& slug,
    const std::vector<holder::model::Project>& existing
);

} // namespace holder::core
