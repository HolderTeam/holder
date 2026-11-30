#pragma once

#include "api/HttpError.h"
#include "api/support/StorageErrors.h"

#include "model/Resource.h"

#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::git {
class GitOps;
}
namespace holder::platform {
class Db;
}
namespace holder::privacy {
class SecretStore;
}

namespace holder::api {

struct AssetContentNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct RecoveredAsset {
  std::filesystem::path path;
  holder::model::Asset asset;
  ~RecoveredAsset();
};

std::shared_ptr<const RecoveredAsset> recover_asset_content(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    const std::string& resource_id,
    const std::string& asset_id,
    const std::optional<std::string>& placement_id,
    std::string_view project_id = {},
    std::optional<long long> max_bytes = std::nullopt
);

} // namespace holder::api
