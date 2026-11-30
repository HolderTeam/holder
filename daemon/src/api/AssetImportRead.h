#pragma once

#include "api/generated/DaemonTypes.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::api {

struct AssetImportJobNotFound : std::runtime_error {
  AssetImportJobNotFound()
      : std::runtime_error("Import job not found.") {}
};

AssetImportJob get_import_job(
    const std::string& job_id,
    std::optional<std::string_view> mcp_project
);

} // namespace holder::api
