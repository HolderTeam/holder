#pragma once

#include "card/CardFrontMatter.h"
#include "git/GitOps.h"
#include "model/Card.h"
#include "model/Location.h"
#include "model/Project.h"
#include "model/Resource.h"
#include "platform/Db.h"
#include "platform/Fs.h"
#include "resource/StorageProvider.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace holder::resource {

struct SelectedAsset;

struct AssetImportRequest {
  std::string project_id;
  std::string card_id;
  std::string location_id;
  std::filesystem::path source_file;
  long long now = 0;
};

struct AssetImportResult {
  std::string resource_id;
  std::string asset_id;
  bool duplicate_reused = false;
  bool link_created = false;
};

enum class AssetImportStage {
  Staging,
  Storing,
  Committing,
};

class AssetImportService {
 public:
  AssetImportService(
      holder::platform::Db& db,
      std::filesystem::path staging_root,
      std::function<std::string()> uuid_v4,
      holder::core::Fs* fs = nullptr,
      holder::git::GitOps* git = nullptr,
      std::function<void(AssetImportStage)> on_stage = {}
  );

  AssetImportResult import_file(const AssetImportRequest& request, StorageProvider& provider);

  // Replace the destination only after downloaded bytes decode and validate.
  // A failure leaves an existing destination intact and removes temporary files.
  void retrieve(
      const std::string& resource_id,
      const std::string& asset_id,
      const std::string& placement_id,
      StorageProvider& provider,
      const std::filesystem::path& destination
  );
  void retrieve(
      const SelectedAsset& selected,
      const holder::model::Placement& placement,
      StorageProvider& provider,
      const std::filesystem::path& destination
  );

  // Stores [selected]'s file again for [project], with that project's key, as [asset_id] of
  // [resource_id]. Gives the asset to save in its manifest. The caller removes the stored object
  // when it doesn't get that far.
  holder::model::Asset copy(
      const SelectedAsset& selected,
      const holder::model::Placement& placement,
      StorageProvider& source,
      const holder::model::Project& project,
      const holder::model::Location& location,
      StorageProvider& destination,
      const std::string& resource_id,
      long long now
  );

 private:
  struct ImportTarget {
    holder::model::Project project;
    holder::model::Card card;
    holder::model::Location location;
  };

  // Throws unless the project, the live card and the storage location are all there.
  ImportTarget require_target(const AssetImportRequest& request);
  // With the project's repository open.
  holder::core::ParsedCardFile read_card(const ImportTarget& target);
  // Attaches an asset the project already has, or the one just stored. Nothing if it is new and
  // has yet to be stored. Sets committed once the project holds it, whatever fails after that.
  std::optional<AssetImportResult> attach(
      const AssetImportRequest& request,
      const holder::model::Project& staged_for,
      const holder::model::ResourceBundle& bundle,
      bool stored,
      bool& committed
  );

  holder::platform::Db& db_;
  std::filesystem::path staging_root_;
  std::function<std::string()> uuid_v4_;
  holder::core::Fs* fs_;
  // Owns the Git handle only when the caller injected none; see the constructor.
  std::unique_ptr<holder::git::RealGitOps> owned_git_;
  holder::git::GitOps* git_;
  std::function<void(AssetImportStage)> on_stage_;
};

} // namespace holder::resource
