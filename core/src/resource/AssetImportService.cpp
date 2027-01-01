#include "resource/AssetImportService.h"

#include "card/CardFrontMatter.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "card/LinkRepo.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSettings.h"
#include "project/Rebuilder.h"
#include "resource/AssetEnvelope.h"
#include "resource/AssetLookup.h"
#include "resource/LocationRepo.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceRepo.h"
#include "text/Ascii.h"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace holder::resource {
namespace {

holder::core::Fs& resolve_fs(holder::core::Fs* fs) {
  static holder::core::RealFs real_fs;
  return fs ? *fs : real_fs;
}

std::string utf8_text(const std::filesystem::path& path) {
  const auto encoded = path.u8string();
  return {encoded.begin(), encoded.end()};
}

std::string lower_extension(const std::filesystem::path& path) {
  auto extension = utf8_text(path.extension());
  std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
    return static_cast<char>(holder::text::ascii::to_lower(ch));
  });
  return extension;
}

std::pair<std::string, std::string> classify(const std::filesystem::path& path) {
  const auto extension = lower_extension(path);
  if (extension == ".jpg" || extension == ".jpeg") return {"image", "image/jpeg"};
  if (extension == ".png") return {"image", "image/png"};
  if (extension == ".gif") return {"image", "image/gif"};
  if (extension == ".webp") return {"image", "image/webp"};
  if (extension == ".svg") return {"image", "image/svg+xml"};
  if (extension == ".pdf") return {"document", "application/pdf"};
  if (extension == ".txt" || extension == ".md") return {"document", "text/plain"};
  return {"thing", "application/octet-stream"};
}

std::string encode_project_blob(const holder::model::Project& project, const std::string& plain) {
  if (project.privacy_mode != "encrypted_git") return plain;
  // stage_asset_file() validates the same project key before either helper is
  // reached; these checks defend future call-order changes.
  if (!project.project_key_id.has_value() || project.project_key_id->empty()) {
    throw std::runtime_error("encrypted project missing project_key_id"); // LCOV_EXCL_LINE
  }
  return holder::privacy::encrypt_project_blob(project.project_id, *project.project_key_id, plain);
}

std::string decode_project_blob(const holder::model::Project& project, const std::string& raw) {
  if (project.privacy_mode != "encrypted_git") return raw;
  if (!project.project_key_id.has_value() || project.project_key_id->empty()) {
    throw std::runtime_error("encrypted project missing project_key_id"); // LCOV_EXCL_LINE
  }
  return holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, raw);
}

std::string object_key_for(
    const holder::model::Location& location,
    const std::string& project_id,
    const std::string& asset_id
) {
  auto prefix = location.configuration.contains("prefix") ? location.configuration.at("prefix")
                                                          : std::string();
  while (!prefix.empty() && prefix.front() == '/')
    prefix.erase(prefix.begin());
  while (!prefix.empty() && prefix.back() == '/')
    prefix.pop_back();
  if (!prefix.empty()) prefix += "/";
  return prefix + project_id + "/" + asset_id + ".holderasset";
}

bool has_resource_link(
    const std::vector<holder::model::CardLink>& links,
    const std::string& resource_id
) {
  return std::any_of(links.begin(), links.end(), [&](const auto& link) {
    return link.to_type == "resource" && link.kind == "attachment" &&
           link.to_card_id == resource_id;
  });
}

void remove_quietly(const std::filesystem::path& path) {
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

} // namespace

AssetImportService::AssetImportService(
    holder::platform::Db& db,
    std::filesystem::path staging_root,
    std::function<std::string()> uuid_v4,
    holder::core::Fs* fs,
    holder::git::GitOps* git,
    std::function<void(AssetImportStage)> on_stage
)
    : db_(db),
      staging_root_(std::move(staging_root)),
      uuid_v4_(std::move(uuid_v4)),
      fs_(&resolve_fs(fs)),
      owned_git_(git ? nullptr : std::make_unique<holder::git::RealGitOps>()),
      git_(git ? git : owned_git_.get()),
      on_stage_(std::move(on_stage)) {
  if (!uuid_v4_) throw std::invalid_argument("uuid generator is required");
}

AssetImportService::ImportTarget AssetImportService::require_target(
    const AssetImportRequest& request
) {
  auto project = holder::project::ProjectRepo(db_).get(request.project_id);
  if (!project.has_value()) throw std::runtime_error("project not found: " + request.project_id);
  auto card = holder::card::CardRepo(db_).get(request.card_id);
  if (!card.has_value() || card->project_id != request.project_id || card->deleted_at.has_value()) {
    throw std::runtime_error("live card not found in project");
  }
  auto location = holder::resource::LocationRepo(db_).get(request.location_id);
  if (!location.has_value() || location->project_id != request.project_id) {
    throw std::runtime_error("storage location not found in project");
  }
  if (card->rel_path != holder::core::card_rel_path(card->card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  return {std::move(*project), std::move(*card), std::move(*location)};
}

// Copying and uploading may take minutes, so neither holds the project's lock: saves and reads go
// on meanwhile. What was checked before them is checked again once the lock is held.
AssetImportResult AssetImportService::import_file(
    const AssetImportRequest& request,
    StorageProvider& provider
) {
  if (!std::filesystem::is_regular_file(request.source_file)) {
    throw std::invalid_argument("asset source must be a readable regular file");
  }
  const auto target = require_target(request);
  {
    auto operation = git_->lock_operation(target.project.root_path);
    git_->open_for_writing(target.project.root_path);
    // A damaged card stops this before the file is copied.
    read_card(target);
  }

  const auto filename = utf8_text(request.source_file.filename());
  const auto [resource_type, media_type] = classify(request.source_file);
  holder::model::ResourceBundle bundle;
  bundle.resource.resource_id = uuid_v4_();
  bundle.resource.project_id = request.project_id;
  bundle.resource.type = resource_type;
  bundle.resource.label = filename;
  bundle.resource.created_at = request.now;
  bundle.resource.updated_at = request.now;

  holder::model::Asset asset;
  asset.asset_id = uuid_v4_();
  asset.resource_id = bundle.resource.resource_id;
  asset.original_filename = filename;
  asset.media_type = media_type;
  asset.created_at = request.now;
  asset.updated_at = request.now;

  holder::model::Placement placement;
  placement.asset_id = asset.asset_id;
  placement.location_id = request.location_id;
  placement.object_key = object_key_for(target.location, request.project_id, asset.asset_id);
  placement.created_at = request.now;

  std::filesystem::create_directories(staging_root_);
  const auto staging_file = staging_root_ / (asset.asset_id + ".staged");
  bool stored = false;
  // Not while the lock is held: removing an upload may take as long as making it.
  const auto remove_upload = [&] {
    if (!stored) return;
    try {
      provider.remove(placement.object_key);
    } catch (...) {
    }
  };
  bool committed = false;
  try {
    if (on_stage_) on_stage_(AssetImportStage::Staging);
    const auto staged = stage_asset_file(
        request.source_file,
        staging_file,
        target.project,
        asset.resource_id,
        asset.asset_id
    );
    asset.byte_size = staged.plaintext.byte_size;
    asset.plaintext_sha256 = staged.plaintext.sha256;
    placement.placement_id = uuid_v4_();
    placement.encoding = staged.encoding;
    placement.stored_byte_size = staged.stored.byte_size;
    placement.stored_sha256 = staged.stored.sha256;
    asset.placements.push_back(placement);
    bundle.assets.push_back(asset);

    auto result = attach(request, target.project, bundle, stored, committed);
    if (!result) {
      if (on_stage_) on_stage_(AssetImportStage::Storing);
      provider
          .put(placement.object_key, staging_file, staged.stored.byte_size, staged.stored.sha256);
      if (!provider.exists(placement.object_key)) {
        throw StorageError(StorageErrorCode::Integrity, "stored object did not become available");
      }
      stored = true;
      result = attach(request, target.project, bundle, stored, committed);
    }
    // The same file was attached while this one was on its way.
    if (result->duplicate_reused) remove_upload();
    remove_quietly(staging_file);
    return *result;
  } catch (...) {
    remove_quietly(staging_file);
    if (!committed) remove_upload();
    throw;
  }
}

holder::core::ParsedCardFile AssetImportService::read_card(const ImportTarget& target) {
  return holder::core::parse_card_for_change(
      decode_project_blob(target.project, fs_->read_file(git_->repo_dir() / target.card.rel_path)),
      target.card
  );
}

std::optional<AssetImportResult> AssetImportService::attach(
    const AssetImportRequest& request,
    const holder::model::Project& staged_for,
    const holder::model::ResourceBundle& bundle,
    bool stored,
    bool& committed
) {
  auto operation = git_->lock_operation(staged_for.root_path);
  const auto target = require_target(request);
  const auto& project = target.project;
  // The copy was made for the project as it was, with its key.
  if (project.root_path != staged_for.root_path ||
      project.privacy_mode != staged_for.privacy_mode ||
      project.project_key_id != staged_for.project_key_id)
    throw std::runtime_error("the project changed while the file was being attached");

  holder::resource::ResourceRepo resources(db_);
  const auto duplicate =
      resources.find_by_asset_hash(request.project_id, bundle.assets.front().plaintext_sha256);
  if (!duplicate.has_value() && !stored) return std::nullopt;
  const auto& attached = duplicate.has_value() ? *duplicate : bundle;
  const auto& resource_id = attached.resource.resource_id;

  holder::card::LinkRepo link_repo(db_);
  auto links = link_repo.list_outgoing(request.project_id, request.card_id);
  const bool link_exists = has_resource_link(links, resource_id);
  AssetImportResult result{
      .resource_id = resource_id,
      .asset_id = attached.assets.front().asset_id,
      .duplicate_reused = duplicate.has_value(),
      .link_created = !link_exists,
  };
  if (duplicate.has_value() && link_exists) return result;

  git_->open_for_writing(project.root_path);
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);

  auto updated_card = target.card;
  // The card may have been saved since the import was asked for.
  updated_card.updated_at = std::max(updated_card.updated_at, request.now);
  const auto& card_path = target.card.rel_path;
  std::string updated_card_blob;
  if (!link_exists) {
    holder::model::CardLink link;
    link.project_id = request.project_id;
    link.from_card_id = request.card_id;
    link.to_card_id = resource_id;
    link.to_type = "resource";
    link.kind = "attachment";
    link.label = bundle.resource.label;
    link.created_at = request.now;
    links.push_back(std::move(link));
    auto parsed_card = read_card(target);
    parsed_card.card = updated_card;
    parsed_card.links = links;
    updated_card_blob = encode_project_blob(project, holder::core::render_card_file(parsed_card));
  }

  std::vector<std::string> paths;
  if (!duplicate.has_value()) {
    const auto resource_path = holder::resource::resource_rel_path(resource_id);
    git_->write_file(
        resource_path,
        encode_project_blob(project, holder::resource::render_resource_manifest(bundle))
    );
    git_->stage_path(resource_path);
    paths.push_back(resource_path);
  }
  if (on_stage_) on_stage_(AssetImportStage::Committing);
  if (!link_exists) {
    git_->write_file(card_path, updated_card_blob);
    git_->stage_path(card_path);
    paths.push_back(card_path);
  }
  if (project.privacy_mode == "encrypted_git")
    holder::privacy::assert_encryption_index_paths_safe(project.root_path, paths);
  git_->commit(
      "Attach " + holder::project::name_in_git_history(
                      project,
                      bundle.resource.label,
                      bundle.resource.resource_id
                  )
  );
  committed = true;

  try {
    holder::platform::Tx tx(db_);
    if (!duplicate.has_value()) resources.put_bundle(bundle);
    if (!link_exists) {
      link_repo.upsert_links(request.project_id, request.card_id, links);
      holder::card::CardRepo(db_).touch_updated(request.card_id, updated_card.updated_at);
    }
    tx.commit();
  } catch (...) {
    holder::store::Rebuilder(db_, nullptr).rebuild_project(project);
  }
  return result;
}

void AssetImportService::retrieve(
    const std::string& resource_id,
    const std::string& asset_id,
    const std::string& placement_id,
    StorageProvider& provider,
    const std::filesystem::path& destination
) {
  const auto lookup = find_resource_asset(db_, resource_id, asset_id);
  if (const auto* failure = std::get_if<AssetLookupFailure>(&lookup)) {
    throw std::runtime_error(
        *failure == AssetLookupFailure::ResourceNotFound ? "resource not found"
                                                         : "asset not found in resource"
    );
  }
  const auto& selected = std::get<SelectedAsset>(lookup);
  const auto* placement = selected.find_placement(placement_id);
  if (!placement) throw std::runtime_error("placement not found in asset");
  retrieve(selected, *placement, provider, destination);
}

void AssetImportService::retrieve(
    const SelectedAsset& selected,
    const holder::model::Placement& placement,
    StorageProvider& provider,
    const std::filesystem::path& destination
) {
  const auto& asset = selected.asset;
  const auto project = holder::project::ProjectRepo(db_).get(selected.project_id);
  if (!project.has_value()) throw std::runtime_error("project not found");
  std::filesystem::create_directories(staging_root_);
  // Concurrent requests for one placement need independent staging files.
  const auto retrieval_id = uuid_v4_();
  const auto download = staging_root_ / (retrieval_id + ".download");
  // Decode and validate beside the destination, so a failed download or integrity
  // check cannot truncate the caller's existing file. A sibling also keeps the
  // final rename on one filesystem.
  const auto recovered = destination.parent_path() / (".holder-retrieve-" + retrieval_id);
  try {
    provider.get(placement.object_key, download);
    recover_asset_file(
        download,
        recovered,
        *project,
        asset.resource_id,
        asset.asset_id,
        placement.encoding,
        {placement.stored_byte_size, placement.stored_sha256},
        {asset.byte_size, asset.plaintext_sha256}
    );
    std::filesystem::rename(recovered, destination);
    remove_quietly(download);
  } catch (...) {
    remove_quietly(download);
    remove_quietly(recovered);
    throw;
  }
}

holder::model::Asset AssetImportService::copy(
    const SelectedAsset& selected,
    const holder::model::Placement& placement,
    StorageProvider& source,
    const holder::model::Project& project,
    const holder::model::Location& location,
    StorageProvider& destination,
    const std::string& resource_id,
    long long now
) {
  auto asset = selected.asset;
  asset.asset_id = uuid_v4_();
  asset.resource_id = resource_id;
  asset.placements.clear();
  std::filesystem::create_directories(staging_root_);
  const auto plain = staging_root_ / (asset.asset_id + ".moving");
  const auto staging_file = staging_root_ / (asset.asset_id + ".staged");
  try {
    retrieve(selected, placement, source, plain);
    const auto staged = stage_asset_file(plain, staging_file, project, resource_id, asset.asset_id);
    remove_quietly(plain);
    holder::model::Placement stored;
    stored.placement_id = uuid_v4_();
    stored.asset_id = asset.asset_id;
    stored.location_id = location.location_id;
    stored.object_key = object_key_for(location, project.project_id, asset.asset_id);
    stored.encoding = staged.encoding;
    stored.stored_byte_size = staged.stored.byte_size;
    stored.stored_sha256 = staged.stored.sha256;
    stored.created_at = now;
    destination.put(stored.object_key, staging_file, staged.stored.byte_size, staged.stored.sha256);
    asset.placements.push_back(std::move(stored));
  } catch (...) {
    remove_quietly(plain);
    remove_quietly(staging_file);
    throw;
  }
  remove_quietly(staging_file);
  return asset;
}

} // namespace holder::resource
