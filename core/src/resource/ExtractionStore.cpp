#include "resource/ExtractionStore.h"

#include "card/CardMutation.h"
#include "git/GitOps.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"

#include <nlohmann/json.hpp>
#include <openssl/sha.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace holder::resource {
namespace {

constexpr auto source_resource = "extraction.source.resource_id";
constexpr auto source_asset = "extraction.source.asset_id";
constexpr auto source_hash = "extraction.source.plaintext_sha256";
constexpr auto operation = "extraction.operation";
constexpr auto processor = "extraction.processor";
constexpr auto version = "extraction.processor_version";
constexpr auto layout = "extraction.text_layout";
constexpr auto pages = "extraction.pages";

std::string field(const holder::model::ResourceMetadata& metadata, const char* name) {
  const auto it = metadata.find(name);
  return it != metadata.end() && it->second.size() == 1 ? it->second.front() : "";
}

} // namespace

std::string extraction_id(
    const ResourceRepo::AssetSource& source,
    const holder::contract::ExtractionProvenance& provenance
) {
  const auto key = nlohmann::json::array({source.project_id,
                                          source.resource_id,
                                          source.asset_id,
                                          source.plaintext_sha256,
                                          provenance.operation,
                                          provenance.processor,
                                          provenance.processor_version,
                                          provenance.text_layout})
                       .dump();
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(key.data()), key.size(), digest);
  std::string id;
  constexpr std::string_view hex = "0123456789abcdef";
  for (const auto byte : digest) {
    id.push_back(hex[byte >> 4]);
    id.push_back(hex[byte & 0xf]);
  }
  return id;
}

bool save_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction
) {
  const auto& source = extraction.source;
  const auto& provenance = extraction.provenance;
  const auto id = extraction_id(
      {extraction.project_id, source.resource_id, source.asset_id, source.plaintext_sha256},
      provenance
  );
  if (id != extraction.extraction_id || extraction.pages.empty())
    throw std::invalid_argument("invalid extraction identity or pages");
  holder::model::ResourceBundle bundle{
      {id,
       extraction.project_id,
       "extraction",
       "PDF text extraction",
       {{source_resource, {source.resource_id}},
        {source_asset, {source.asset_id}},
        {source_hash, {source.plaintext_sha256}},
        {operation, {provenance.operation}},
        {processor, {provenance.processor}},
        {version, {provenance.processor_version}},
        {layout, {provenance.text_layout}}},
       extraction.created_at,
       extraction.created_at},
      {}
  };
  auto& saved_pages = bundle.resource.metadata[pages];
  for (const auto& page : extraction.pages) {
    if (std::cmp_not_equal(page.page_number, saved_pages.size() + 1))
      throw std::invalid_argument("extraction pages must be contiguous and one-based");
    saved_pages.push_back(page.text);
  }
  auto encoded = render_resource_manifest(bundle);
  auto project = holder::project::ProjectRepo(db).get(extraction.project_id);
  if (!project) return false;
  const auto guard = git.lock_operation(project->root_path);
  const auto current_project = holder::project::ProjectRepo(db).get(extraction.project_id);
  if (!current_project || current_project->root_path != project->root_path) return false;
  ResourceRepo repo(db);
  if (repo.contains(id)) return false;
  const auto owner = repo.get_bundle(source.resource_id);
  if (!owner || owner->resource.project_id != extraction.project_id ||
      std::none_of(owner->assets.begin(), owner->assets.end(), [&](const auto& asset) {
        return asset.asset_id == source.asset_id &&
               asset.plaintext_sha256 == source.plaintext_sha256 &&
               asset.media_type == "application/pdf";
      })) {
    return false;
  }
  if (current_project->privacy_mode == "encrypted_git") {
    if (!current_project->project_key_id)
      throw std::runtime_error("encrypted project missing key ID");
    encoded = holder::privacy::encrypt_project_blob(
        current_project->project_id,
        *current_project->project_key_id,
        encoded
    );
  }
  git.open_or_init(current_project->root_path);
  const auto path = resource_rel_path(id);
  holder::core::RealFs fs;
  holder::platform::Tx tx(db);
  repo.put_bundle(bundle);
  holder::card::commit_project_mutation(
      fs,
      git,
      *current_project,
      tx,
      {path},
      {},
      {{path, std::move(encoded)}},
      "Save PDF text extraction"
  );
  return true;
}

std::vector<holder::contract::Extraction> read_extractions(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& asset_id
) {
  std::vector<holder::contract::Extraction> out;
  for (const auto& resource : ResourceRepo(db).list_for_extraction_source(project_id, asset_id)) {
    const auto& metadata = resource.metadata;
    const auto text = metadata.find(pages);
    if (text == metadata.end() || text->second.empty()) continue;
    holder::contract::Extraction extraction{
        resource.resource_id,
        resource.project_id,
        {field(metadata, source_resource),
         field(metadata, source_asset),
         field(metadata, source_hash)},
        {field(metadata, operation),
         field(metadata, processor),
         field(metadata, version),
         field(metadata, layout)},
        {},
        resource.created_at
    };
    if (extraction.source.resource_id.size() < 4 || extraction.source.asset_id != asset_id ||
        extraction.source.plaintext_sha256.size() != 64 ||
        extraction.provenance.operation.empty() || extraction.provenance.processor.empty() ||
        extraction.provenance.processor_version.empty() ||
        extraction.provenance.text_layout.empty()) {
      continue;
    }
    int page_number = 0;
    for (const auto& page : text->second)
      extraction.pages.push_back({++page_number, page});
    out.push_back(std::move(extraction));
  }
  return out;
}

} // namespace holder::resource
