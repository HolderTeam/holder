#include "resource/AssetLookup.h"

#include "resource/LocationRepo.h"
#include "resource/ResourceRepo.h"

#include <algorithm>
#include <utility>

namespace holder::resource {

std::variant<SelectedAsset, AssetLookupFailure> find_resource_asset(
    holder::platform::Db& db,
    const std::string& resource_id,
    std::string_view asset_id,
    std::string_view project_id
) {
  auto bundle = ResourceRepo(db).get_bundle(resource_id);
  if (!bundle || (!project_id.empty() && bundle->resource.project_id != project_id))
    return AssetLookupFailure::ResourceNotFound;

  const auto asset =
      std::find_if(bundle->assets.begin(), bundle->assets.end(), [&](const auto& item) {
        return item.asset_id == asset_id;
      });
  if (asset == bundle->assets.end()) return AssetLookupFailure::AssetNotFound;
  return SelectedAsset{std::move(bundle->resource.project_id), std::move(*asset)};
}

const holder::model::Placement* SelectedAsset::find_placement(
    const std::optional<std::string>& placement_id
) const {
  const auto placement =
      std::find_if(asset.placements.begin(), asset.placements.end(), [&](const auto& item) {
        return !placement_id || item.placement_id == *placement_id;
      });
  return placement == asset.placements.end() ? nullptr : &*placement;
}

std::optional<holder::model::Location> SelectedAsset::find_location(
    holder::platform::Db& db,
    const holder::model::Placement& placement
) const {
  auto location = LocationRepo(db).get(placement.location_id);
  if (!location || location->project_id != project_id) return std::nullopt;
  return location;
}

} // namespace holder::resource
