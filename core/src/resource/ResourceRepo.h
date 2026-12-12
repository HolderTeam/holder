#pragma once

#include "model/Resource.h"
#include "platform/Db.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::resource {

class ResourceRepo {
 public:
  explicit ResourceRepo(holder::platform::Db& db);

  void add(const holder::model::Resource& resource);
  std::optional<holder::model::Resource> get(const std::string& resource_id) const;
  bool contains(const std::string& resource_id) const;
  std::optional<holder::model::ResourceBundle> get_bundle(const std::string& resource_id) const;
  std::optional<holder::model::ResourceBundle> find_by_asset_hash(
      const std::string& project_id,
      const std::string& plaintext_sha256
  ) const;
  void put_bundle(const holder::model::ResourceBundle& bundle);
  void replace_metadata(const holder::model::Resource& resource);
  void update(const holder::model::Resource& resource);
  std::vector<holder::model::Resource> list(const std::string& project_id) const;
  std::vector<holder::model::Resource> list_for_extraction_source(
      const std::string& project_id,
      const std::string& asset_id
  ) const;
  std::vector<std::string> list_ids_of_type(const std::string& type) const;
  struct SavedTranslation {
    std::string resource_id;
    std::string source_revision;
    bool automatic;
    std::string label;
    std::int64_t created_at;
  };
  std::vector<SavedTranslation> list_translations(
      const std::string& project_id,
      const std::string& extraction_id,
      const std::string& target_language
  ) const;
  struct TranslationSource {
    std::string translation_id;
    std::string extraction_id;
    std::string revision_oid;
    std::string label;
    std::int64_t created_at;
    bool automatic;
  };
  // An indexed asset match or a legacy translation with no recorded source asset.
  std::vector<TranslationSource> translation_sources_for_asset(
      const std::string& project_id,
      const std::string& asset_id
  ) const;
  std::int64_t latest_translation_save_order(const std::string& project_id) const;
  bool has_extraction_source(
      const std::string& project_id,
      const std::string& asset_id,
      std::string_view operation
  ) const;
  struct AssetSource {
    std::string project_id;
    std::string resource_id;
    std::string asset_id;
    std::string plaintext_sha256;
    std::string media_type = "application/pdf";
  };
  std::vector<AssetSource> list_extraction_sources(const std::string& after_asset_id, int limit)
      const;
  // Authoritative live-card attachment join; unrelated link kinds/types are excluded.
  std::vector<holder::model::Resource> list_for_card(
      const std::string& project_id,
      const std::string& card_id,
      int limit = 100,
      int offset = 0
  ) const;
  void remove(const std::string& resource_id);
  void remove_project(const std::string& project_id);

 private:
  holder::platform::Db& db_;
};

} // namespace holder::resource
