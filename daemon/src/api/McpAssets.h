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

void apply_asset_transfer_limits(nlohmann::json& tool);

nlohmann::json invoke_asset_tool(
    std::string_view name,
    const nlohmann::json& arguments,
    const nlohmann::json& input_schema,
    std::string_view project,
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    AssetImportFinished finished
);

} // namespace holder::api::mcp
