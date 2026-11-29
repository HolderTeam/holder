#pragma once

#include "api/Schemas.h"

#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::api {

struct AssetImportJobNotFound : std::runtime_error {
  AssetImportJobNotFound()
      : std::runtime_error("Import job not found.") {}
};

AssetImportJobResponse get_import_job(
    const std::string& job_id,
    std::optional<std::string_view> mcp_project = std::nullopt
);
nlohmann::json asset_import_job_json(const AssetImportJob& job);

} // namespace holder::api
