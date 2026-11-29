#pragma once

#include "api/AssetImportWrite.h"

#include <nlohmann/json.hpp>
#include <string_view>

namespace holder::platform {
class Db;
}
namespace holder::privacy {
class SecretStore;
}
namespace holder::git {
class GitOps;
}

namespace holder::api::mcp {

nlohmann::json asset_tools(const nlohmann::json& import_job_schema);
bool is_asset_tool(std::string_view name);
bool asset_tool_requires_write(std::string_view name);

nlohmann::json invoke_asset_tool(
    std::string_view name,
    const nlohmann::json& arguments,
    std::string_view project,
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    AssetImportFinished finished
);

} // namespace holder::api::mcp
