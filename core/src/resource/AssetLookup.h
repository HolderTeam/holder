#pragma once

#include "model/Location.h"
#include "model/Resource.h"
#include "platform/Db.h"

#include <optional>
#include <string_view>
#include <variant>

namespace holder::resource {

struct SelectedAsset {
  std::string project_id;
  holder::model::Asset asset;

  const holder::model::Placement* find_placement(const std::optional<std::string>& placement_id
  ) const;
  std::optional<holder::model::Location> find_location(
      holder::platform::Db& db,
      const holder::model::Placement& placement
  ) const;
};

enum class AssetLookupFailure { ResourceNotFound, AssetNotFound };

// Derive ownership from the resource, optionally requiring it to match a project grant.
std::variant<SelectedAsset, AssetLookupFailure> find_resource_asset(
    holder::platform::Db& db,
    const std::string& resource_id,
    std::string_view asset_id,
    std::string_view project_id = {}
);

} // namespace holder::resource
