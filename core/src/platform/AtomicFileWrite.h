#pragma once

#ifdef __APPLE__
#include <filesystem>

namespace holder::core::detail {

// Create a private staging file for replacing an existing file. The caller owns the descriptor.
int open_private_replacement(const std::filesystem::path& path);

} // namespace holder::core::detail
#endif
