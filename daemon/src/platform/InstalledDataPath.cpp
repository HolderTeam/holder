#include "platform/InstalledDataPath.h"

#ifndef HOLDER_INSTALL_DATADIR
#define HOLDER_INSTALL_DATADIR ""
#endif

namespace holder::core {

std::optional<std::filesystem::path> installed_data_path(const std::filesystem::path& rel_path) {
  return installed_data_path_in(HOLDER_INSTALL_DATADIR, rel_path);
}

std::optional<std::filesystem::path> installed_data_path_in(
    const std::filesystem::path& root,
    const std::filesystem::path& rel_path
) {
  if (root.empty()) return std::nullopt;

  std::filesystem::path candidate = root / rel_path;
  // A relocated binary's configured install drive can be unavailable.
  std::error_code error;
  if (std::filesystem::exists(candidate, error)) return candidate;

  return std::nullopt;
}

} // namespace holder::core
