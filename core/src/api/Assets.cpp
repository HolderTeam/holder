// Asset files from contract/interface/resources: importing a local file into a project, and writing
// an asset's bytes back out to one, through this device's storage providers.
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"

#include "capi/Context.h"
#include "capi/StorageProviders.h"
#include "identity/Uuid.h"
#include "project/ProjectRepo.h"
#include "resource/AssetImportService.h"
#include "resource/AssetLookup.h"
#include "resource/LocationRepo.h"
#include "resource/StorageProvider.h"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>

namespace holder::contract {
namespace {

std::filesystem::path utf8_path(const std::string& path) {
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

holder::resource::AssetImportService service(holder_context& context) {
  return {
      context.db,
      context.data_dir / "server" / "asset-staging",
      holder::identity::uuid_v4,
      nullptr,
      context.git
  };
}

// Runs body, turning a failed integrity check into DataCorrupted and a bad source into an invalid
// argument.
template <class Body> decltype(auto) with_asset_errors(Body&& body) {
  return with_contract_errors([&]() -> decltype(auto) {
    try {
      return std::forward<Body>(body)();
    } catch (const holder::resource::StorageError& error) {
      if (error.code() == holder::resource::StorageErrorCode::Integrity)
        throw DataCorrupted(error.what());
      throw;
    } catch (const std::invalid_argument& error) {
      throw InvalidArgument(error.what());
    }
  });
}

AssetImport import_file(holder_context& context, const AssetImportRequest& request) {
  if (request.project_id.empty() || request.card_id.empty() || request.location_id.empty() ||
      request.source_path.empty())
    throw InvalidArgument("project_id, card_id, location_id and source_path must not be empty");
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("project not found: " + request.project_id);
  auto store = card_store(context);
  live_card(store, request.project_id, request.card_id);
  const auto location = holder::resource::LocationRepo(context.db).get(request.location_id);
  if (!location || location->project_id != request.project_id)
    throw NotFound("storage location not found in project: " + request.location_id);
  std::error_code error;
  const auto source = utf8_path(request.source_path);
  if (!std::filesystem::is_regular_file(source, error))
    throw InvalidArgument("the source must be a readable regular file");

  holder::resource::AssetImportRequest import;
  import.project_id = request.project_id;
  import.card_id = request.card_id;
  import.location_id = request.location_id;
  import.source_file = source;
  import.now = now_epoch_seconds();
  const auto provider = holder::capi::storage_provider(context, location->provider);
  const auto result = service(context).import_file(import, *provider);
  return {result.resource_id, result.asset_id, result.duplicate_reused, result.link_created};
}

AssetFile retrieve(
    holder_context& context,
    const std::string& resource_id,
    const std::string& asset_id,
    const std::optional<std::string>& placement_id,
    const std::string& destination_path
) {
  using holder::resource::AssetLookupFailure;
  using holder::resource::SelectedAsset;

  const auto lookup = holder::resource::find_resource_asset(context.db, resource_id, asset_id);
  if (const auto* failure = std::get_if<AssetLookupFailure>(&lookup)) {
    throw NotFound(
        *failure == AssetLookupFailure::ResourceNotFound
            ? "resource not found: " + resource_id
            : "asset not found in resource: " + asset_id
    );
  }
  const auto& selected = std::get<SelectedAsset>(lookup);
  const auto* placement = selected.find_placement(placement_id);
  if (!placement)
    throw NotFound(
        placement_id ? "placement not found in asset: " + *placement_id
                     : "asset has no stored placements"
    );
  const auto location = selected.find_location(context.db, *placement);
  if (!location) throw NotFound("storage location not found in project: " + placement->location_id);

  const auto provider = holder::capi::storage_provider(context, location->provider);
  const auto destination = utf8_path(destination_path);
  service(context).retrieve(selected, *placement, *provider, destination);
  return {
      destination_path,
      selected.asset.original_filename,
      selected.asset.media_type,
      selected.asset.byte_size
  };
}

} // namespace

AssetImport import_asset_file(holder_context& context, const AssetImportRequest& request) {
  return with_asset_errors([&] {
    return import_file(context, request);
  });
}

AssetFile retrieve_asset_file(
    holder_context& context,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> placement_id,
    std::string destination_path
) {
  return with_asset_errors([&] {
    return retrieve(context, resource_id, asset_id, placement_id, destination_path);
  });
}

} // namespace holder::contract
