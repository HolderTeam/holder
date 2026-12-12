#pragma once

#include <filesystem>
#include <optional>

namespace holder::core {

std::optional<std::filesystem::path> installed_data_path(const std::filesystem::path& rel_path);

std::optional<std::filesystem::path> installed_data_path_in(
    const std::filesystem::path& root,
    const std::filesystem::path& rel_path
);

} // namespace holder::core
