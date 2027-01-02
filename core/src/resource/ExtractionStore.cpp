#include "resource/ExtractionStore.h"

#include "card/CardMutation.h"
#include "git/GitOps.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/DocumentTitle.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"

#include <nlohmann/json.hpp>
#include <openssl/sha.h>

#include <algorithm>
#include <charconv>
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
constexpr auto ocr_version = "extraction.ocr.processor_version";
constexpr auto ocr_language = "extraction.ocr.language";
constexpr auto ocr_pages = "extraction.ocr.page_numbers";
constexpr auto deferred_ocr = "extraction.ocr.deferred_page_numbers";
constexpr auto deleted_id = "extraction.deleted_id";
constexpr auto title_text = "extraction.title";
constexpr auto title_method = "extraction.title_method";

std::string field(const holder::model::ResourceMetadata& metadata, const char* name) {
  const auto it = metadata.find(name);
  return it != metadata.end() && it->second.size() == 1 ? it->second.front() : "";
}

bool valid_ocr(const holder::contract::OcrProvenance& ocr, std::size_t page_count) {
  return !ocr.processor_version.empty() && !ocr.language.empty() && !ocr.pages.empty() &&
         ocr.pages.front().page_number > 0 &&
         !std::cmp_greater(ocr.pages.back().page_number, page_count) &&
         std::ranges::adjacent_find(
             ocr.pages,
             std::greater_equal{},
             &holder::contract::OcrPage::page_number
         ) == ocr.pages.end();
}

std::string scoped_id(
    std::string_view kind,
    std::string_view project,
    std::string_view asset,
    std::string_view op
) {
  const auto key = nlohmann::json::array({kind, project, asset, op}).dump();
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

bool matches_source(
    const holder::model::Resource& resource,
    const ResourceRepo::AssetSource& asset,
    std::string_view op
) {
  return resource.type == "extraction" && resource.project_id == asset.project_id &&
         field(resource.metadata, source_asset) == asset.asset_id &&
         field(resource.metadata, source_resource) == asset.resource_id &&
         field(resource.metadata, operation) == op;
}

std::optional<std::string> head_with_extraction(
    const holder::model::Project& project,
    const std::string& id
) {
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  const auto head = repo.head_oid();
  if (head && repo.read_blob_at(*head, resource_rel_path(id))) return head;
  return std::nullopt;
}

} // namespace

std::vector<std::pair<std::string, std::string>> extraction_ids_after_move(
    const std::string& asset_id,
    const std::string& from_project,
    const std::string& to_project
) {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto* op : {"pdf_embedded_text", image_ocr_operation})
    for (const auto* kind : {"automatic_extraction", extraction_suppression_type})
      out.emplace_back(
          scoped_id(kind, from_project, asset_id, op),
          scoped_id(kind, to_project, asset_id, op)
      );
  return out;
}

std::string extraction_deletion_id(
    const std::string& project_id,
    const std::string& extraction_id
) {
  return scoped_id(deleted_id, project_id, extraction_id, {});
}

std::string extraction_id(const ResourceRepo::AssetSource& source, std::string_view op) {
  return scoped_id("automatic_extraction", source.project_id, source.asset_id, op);
}

bool needs_extraction(
    const ResourceRepo& repo,
    const ResourceRepo::AssetSource& source,
    std::string_view op
) {
  const auto id = extraction_id(source, op);
  return !repo.contains(id) && !repo.contains(scoped_id(deleted_id, source.project_id, id, {})) &&
         !repo.contains(
             scoped_id(extraction_suppression_type, source.project_id, source.asset_id, op)
         ) &&
         !repo.has_extraction_source(source.project_id, source.asset_id, op);
}

std::vector<holder::model::ResourceBundle> extraction_deletion_records(
    const holder::model::Resource& extraction,
    long long now
) {
  if (extraction.type != "extraction") return {};
  const auto asset_id = field(extraction.metadata, source_asset);
  const auto op = field(extraction.metadata, operation);
  if (asset_id.empty() || op.empty()) return {};
  const auto marker = [&](std::string id, holder::model::ResourceMetadata metadata) {
    return holder::model::ResourceBundle{
        {std::move(id),
         extraction.project_id,
         extraction_suppression_type,
         "Extraction suppression",
         std::move(metadata),
         now,
         now},
        {}
    };
  };
  // Separate the asset's automatic-extraction preference from deletion of this document.
  // Re-extracting the asset must leave deleted alternatives suppressed.
  return {
      marker(scoped_id(extraction_suppression_type, extraction.project_id, asset_id, op), {}),
      marker(
          scoped_id(deleted_id, extraction.project_id, extraction.resource_id, {}),
          {{deleted_id, {extraction.resource_id}}}
      )
  };
}

std::optional<std::string> suppressed_extraction_id(const holder::model::Resource& marker) {
  if (marker.type != extraction_suppression_type) return std::nullopt;
  auto id = field(marker.metadata, deleted_id);
  if (id.empty() || marker.resource_id != scoped_id(deleted_id, marker.project_id, id, {}))
    return std::nullopt;
  return id;
}

std::optional<std::string> extraction_revision(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& asset,
    std::string_view op,
    const std::string& id
) {
  const auto project = holder::project::ProjectRepo(db).get(asset.project_id);
  if (!project) return std::nullopt;
  const auto mutex = holder::git::repo_mutex_for(path_from_utf8(project->root_path));
  const std::lock_guard guard(*mutex);
  const auto current = holder::project::ProjectRepo(db).get(asset.project_id);
  if (!current || current->root_path != project->root_path) return std::nullopt;
  const auto resource = ResourceRepo(db).get(id);
  if (!resource || !matches_source(*resource, asset, op)) return std::nullopt;
  return head_with_extraction(*project, id);
}

std::optional<std::string> deferred_ocr_revision(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& asset,
    std::string_view op
) {
  const auto id = extraction_id(asset, op);
  const ResourceRepo repo(db);
  const auto resource = repo.get(id);
  if (!resource || !resource->metadata.contains(deferred_ocr) ||
      field(resource->metadata, source_hash) != asset.plaintext_sha256 ||
      repo.contains(scoped_id(extraction_suppression_type, asset.project_id, asset.asset_id, op)))
    return std::nullopt;
  return extraction_revision(db, asset, op, id);
}

holder::contract::DeferredPdfOcr read_deferred_pdf_ocr(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& asset
) {
  constexpr auto op = "pdf_embedded_text";
  const auto project = holder::project::ProjectRepo(db).get(asset.project_id);
  if (!project) return {};
  const auto mutex = holder::git::repo_mutex_for(path_from_utf8(project->root_path));
  const std::lock_guard guard(*mutex);
  auto revision = deferred_ocr_revision(db, asset, op);
  if (!revision) return {};
  const auto resource = ResourceRepo(db).get(extraction_id(asset, op));
  if (!resource) return {};
  const auto pending = resource->metadata.find(deferred_ocr);
  if (pending == resource->metadata.end() || pending->second.empty()) return {};
  std::vector<holder::contract::OcrPage> numbers;
  for (const auto& value : pending->second) {
    std::int32_t number = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end ||
        number <= (numbers.empty() ? 0 : numbers.back().page_number))
      return {};
    numbers.push_back({number});
  }
  return {std::move(revision), std::move(numbers)};
}

namespace {

std::optional<holder::contract::Extraction> save(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    holder::contract::Extraction extraction,
    std::optional<ExtractionSaveMode> mode,
    const std::optional<std::string>& base_revision,
    const std::string& alternative_id,
    const std::optional<holder::contract::OcrProvenance>& ocr,
    const std::vector<int>& deferred_pages = {},
    bool complete_ocr = false
) {
  const auto& source = extraction.source;
  const auto& provenance = extraction.provenance;
  const ResourceRepo::AssetSource asset{
      extraction.project_id,
      source.resource_id,
      source.asset_id,
      source.plaintext_sha256
  };
  const auto automatic_id = extraction_id(asset, provenance.operation);
  const auto id = complete_ocr                              ? automatic_id
                  : mode == ExtractionSaveMode::Replace     ? extraction.extraction_id
                  : mode == ExtractionSaveMode::Alternative ? alternative_id
                                                            : automatic_id;
  if (id.empty() || extraction.pages.empty())
    throw std::invalid_argument("invalid extraction identity or pages");
  holder::model::ResourceBundle bundle{
      {id,
       extraction.project_id,
       "extraction",
       provenance.operation == image_ocr_operation ? "Image text extraction"
                                                   : "PDF text extraction",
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
  if (ocr) {
    if (!valid_ocr(*ocr, saved_pages.size())) throw std::invalid_argument("invalid OCR provenance");
    auto& metadata = bundle.resource.metadata;
    metadata[ocr_version] = {ocr->processor_version};
    metadata[ocr_language] = {ocr->language};
    for (const auto& page : ocr->pages)
      metadata[ocr_pages].push_back(std::to_string(page.page_number));
  }
  for (const auto page : deferred_pages)
    bundle.resource.metadata[deferred_ocr].push_back(std::to_string(page));
  auto project = holder::project::ProjectRepo(db).get(extraction.project_id);
  if (!project) return std::nullopt;
  const auto guard = git.lock_operation(path_from_utf8(project->root_path));
  const auto current_project = holder::project::ProjectRepo(db).get(extraction.project_id);
  if (!current_project || current_project->root_path != project->root_path) return std::nullopt;
  ResourceRepo repo(db);
  const auto owner = repo.get_bundle(source.resource_id);
  if (!owner || owner->resource.project_id != extraction.project_id) return std::nullopt;
  const auto stored = std::ranges::find_if(owner->assets, [&](const auto& candidate) {
    return candidate.asset_id == source.asset_id &&
           candidate.plaintext_sha256 == source.plaintext_sha256 &&
           (provenance.operation == image_ocr_operation
                ? is_ocr_image(candidate.media_type)
                : candidate.media_type == "application/pdf");
  });
  if (stored == owner->assets.end()) return std::nullopt;
  if (stored->media_type == "application/pdf") {
    // A renamed single-file resource supplies an explicit document title.
    const auto custom = owner->assets.size() == 1 &&
                        owner->resource.label != stored->original_filename;
    if (custom || !extraction.title) {
      extraction.title = resolve_document_title(
          {{},
           stored->original_filename,
           {},
           custom ? std::string_view(owner->resource.label) : std::string_view{}}
      );
    }
    if (extraction.title) {
      bundle.resource.metadata[title_text] = {extraction.title->text};
      bundle.resource.metadata[title_method] = {extraction.title->method};
    }
  }
  const auto suppression_id = scoped_id(
      extraction_suppression_type,
      asset.project_id,
      asset.asset_id,
      provenance.operation
  );
  const auto marker = mode ? repo.get(suppression_id) : std::nullopt;
  if (complete_ocr && marker) return std::nullopt;
  const bool clear_suppression = marker && marker->type == extraction_suppression_type &&
                                 marker->project_id == asset.project_id;
  if (mode == ExtractionSaveMode::Replace) {
    const auto existing = repo.get_bundle(id);
    if (!base_revision || !existing ||
        !matches_source(existing->resource, asset, provenance.operation))
      return std::nullopt;
    holder::git::GitRepo history;
    history.open_existing(path_from_utf8(current_project->root_path));
    const auto head = history.head_oid();
    const auto path = resource_rel_path(id);
    if (!head || (complete_ocr && !history.head_contains_commit(*base_revision)))
      return std::nullopt;
    const auto before = history.read_blob_at(*base_revision, path);
    if (!before || before != history.read_blob_at(*head, path) || !history.path_is_clean(path))
      return std::nullopt;
    auto updated = *existing;
    if (complete_ocr) {
      auto& metadata = updated.resource.metadata;
      const auto pending = metadata.find(deferred_ocr);
      const auto old_pages = metadata.find(pages);
      if (id != automatic_id || field(metadata, source_hash) != source.plaintext_sha256 ||
          pending == metadata.end() || pending->second.empty() || old_pages == metadata.end() ||
          old_pages->second.size() != saved_pages.size() || metadata.contains(ocr_pages))
        return std::nullopt;
      std::vector<std::string> recognized;
      int previous = 0;
      for (const auto& value : pending->second) {
        int number = 0;
        const auto end = value.data() + value.size();
        const auto parsed = std::from_chars(value.data(), end, number);
        if (parsed.ec != std::errc{} || parsed.ptr != end || number <= previous ||
            std::cmp_greater(number, saved_pages.size()))
          return std::nullopt;
        previous = number;
        const auto index = static_cast<std::size_t>(
            number - 1
        ); // 1 to the page count, checked above
        auto& old_text = old_pages->second[index];
        if (old_text.find_first_not_of(" \t\r\n\f\v") != std::string::npos) continue;
        old_text = saved_pages[index];
        if (ocr && std::ranges::binary_search(
                       ocr->pages,
                       number,
                       {},
                       &holder::contract::OcrPage::page_number
                   ))
          recognized.push_back(value);
      }
      if (!recognized.empty()) {
        metadata[ocr_version] = {ocr->processor_version};
        metadata[ocr_language] = {ocr->language};
        metadata[ocr_pages] = std::move(recognized);
      }
    } else {
      updated.resource.metadata.erase(ocr_version);
      updated.resource.metadata.erase(ocr_language);
      updated.resource.metadata.erase(ocr_pages);
      for (auto& [name, values] : bundle.resource.metadata)
        updated.resource.metadata.insert_or_assign(name, std::move(values));
    }
    if (field(updated.resource.metadata, title_text).empty() && extraction.title) {
      updated.resource.metadata[title_text] = {extraction.title->text};
      updated.resource.metadata[title_method] = {extraction.title->method};
    }
    updated.resource.metadata.erase(deferred_ocr);
    const auto saved_title = field(updated.resource.metadata, title_text);
    if (!saved_title.empty())
      extraction.title = holder::contract::DocumentTitle{
          saved_title,
          field(updated.resource.metadata, title_method)
      };
    if (updated.resource.metadata == existing->resource.metadata && !clear_suppression) {
      extraction.created_at = existing->resource.created_at;
      return extraction;
    }
    updated.resource.updated_at = extraction.created_at;
    bundle = std::move(updated);
  } else if (repo.contains(id) || (!mode && !needs_extraction(repo, asset, provenance.operation)) ||
             (mode == ExtractionSaveMode::Create &&
              repo.has_extraction_source(asset.project_id, asset.asset_id, provenance.operation))) {
    return std::nullopt;
  }
  auto encoded = render_resource_manifest(bundle);
  if (current_project->privacy_mode == "encrypted_git") {
    if (!current_project->project_key_id)
      throw std::runtime_error("encrypted project missing key ID");
    encoded = holder::privacy::encrypt_project_blob(
        current_project->project_id,
        *current_project->project_key_id,
        encoded
    );
  }
  git.open_for_writing(path_from_utf8(current_project->root_path));
  const auto path = resource_rel_path(id);
  std::vector<std::string> paths{path};
  std::vector<std::string> deletions;
  holder::core::RealFs fs;
  holder::platform::Tx tx(db);
  if (clear_suppression) {
    const auto marker_path = resource_rel_path(suppression_id);
    paths.push_back(marker_path);
    deletions.push_back(marker_path);
    repo.remove(suppression_id);
  }
  if (mode == ExtractionSaveMode::Create) {
    const auto deletion_id = scoped_id(deleted_id, asset.project_id, id, {});
    const auto deletion = repo.get(deletion_id);
    if (deletion && deletion->project_id == asset.project_id &&
        suppressed_extraction_id(*deletion) == id) {
      const auto deletion_path = resource_rel_path(deletion_id);
      paths.push_back(deletion_path);
      deletions.push_back(deletion_path);
      repo.remove(deletion_id);
    }
  }
  if (mode == ExtractionSaveMode::Replace)
    repo.replace_metadata(bundle.resource);
  else
    repo.put_bundle(bundle);
  holder::card::commit_project_mutation(
      fs,
      git,
      *current_project,
      tx,
      paths,
      {},
      {{path, std::move(encoded)}},
      complete_ocr                          ? "Complete deferred PDF OCR"
      : mode == ExtractionSaveMode::Replace ? "Revise text extraction"
                                            : "Save text extraction",
      deletions
  );
  extraction.extraction_id = id;
  extraction.created_at = bundle.resource.created_at;
  return extraction;
}

} // namespace

bool save_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction,
    const std::optional<holder::contract::OcrProvenance>& ocr,
    const std::vector<int>& deferred_pages
) {
  return save(db, git, extraction, std::nullopt, std::nullopt, {}, ocr, deferred_pages).has_value();
}

bool complete_deferred_ocr(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction,
    const std::string& base_revision,
    const std::optional<holder::contract::OcrProvenance>& ocr
) {
  return save(db, git, extraction, ExtractionSaveMode::Replace, base_revision, {}, ocr, {}, true)
      .has_value();
}

std::optional<holder::contract::Extraction> save_reviewed_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    holder::contract::Extraction extraction,
    ExtractionSaveMode mode,
    const std::optional<std::string>& base_revision,
    const std::string& alternative_id,
    const std::optional<holder::contract::OcrProvenance>& ocr
) {
  return save(db, git, std::move(extraction), mode, base_revision, alternative_id, ocr);
}

std::optional<holder::contract::Extraction> decode_extraction(
    const holder::model::Resource& resource
) {
  if (resource.type != "extraction") return std::nullopt;
  const auto& metadata = resource.metadata;
  const auto text = metadata.find(pages);
  if (text == metadata.end() || text->second.empty()) return std::nullopt;
  holder::contract::Extraction extraction{
      resource.resource_id,
      resource.project_id,
      {field(metadata, source_resource), field(metadata, source_asset), field(metadata, source_hash)
      },
      {field(metadata, operation),
       field(metadata, processor),
       field(metadata, version),
       field(metadata, layout)},
      {},
      resource.created_at,
      std::nullopt
  };
  if (extraction.source.resource_id.size() < 4 || extraction.source.asset_id.empty() ||
      extraction.source.plaintext_sha256.size() != 64 || extraction.provenance.operation.empty() ||
      extraction.provenance.processor.empty() || extraction.provenance.processor_version.empty() ||
      extraction.provenance.text_layout.empty()) {
    return std::nullopt;
  }
  int page_number = 0;
  for (const auto& page : text->second)
    extraction.pages.push_back({++page_number, page});
  const auto title = field(metadata, title_text);
  const auto method = field(metadata, title_method);
  if (!title.empty() && !method.empty())
    extraction.title = holder::contract::DocumentTitle{title, method};
  return extraction;
}

std::optional<holder::contract::OcrProvenance> decode_extraction_ocr(
    const holder::model::Resource& resource
) {
  if (resource.type != "extraction") return std::nullopt;
  const auto& metadata = resource.metadata;
  const auto numbers = metadata.find(ocr_pages);
  if (numbers == metadata.end() && !metadata.contains(ocr_language) &&
      !metadata.contains(ocr_version))
    return std::nullopt;
  const auto text = metadata.find(pages);
  if (numbers == metadata.end() || text == metadata.end())
    throw std::invalid_argument("incomplete OCR provenance");
  holder::contract::OcrProvenance ocr{
      field(metadata, ocr_version),
      field(metadata, ocr_language),
      {}
  };
  for (const auto& value : numbers->second) {
    int number = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
      throw std::invalid_argument("invalid OCR page number");
    ocr.pages.push_back({number});
  }
  if (!valid_ocr(ocr, text->second.size())) throw std::invalid_argument("invalid OCR provenance");
  return ocr;
}

std::vector<holder::contract::Extraction> read_extractions(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& asset_id
) {
  std::vector<holder::contract::Extraction> out;
  for (const auto& resource : ResourceRepo(db).list_for_extraction_source(project_id, asset_id)) {
    if (auto result = decode_extraction(resource); result && result->source.asset_id == asset_id) {
      if (const auto owner = ResourceRepo(db).get_bundle(result->source.resource_id);
          owner && owner->resource.project_id == project_id)
        result->title = effective_document_title(*owner, *result);
      out.push_back(std::move(*result));
    }
  }
  return out;
}

static bool valid_extraction_id(const std::string& id) {
  constexpr auto id_characters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
  return id.size() >= 4 && id.find_first_not_of(id_characters) == std::string::npos;
}

bool valid_extraction_reference(const holder::contract::DocumentRevision& source) {
  return valid_extraction_id(source.resource_id) && source.revision_oid.size() == 40 &&
         source.revision_oid.find_first_not_of("0123456789abcdef") == std::string::npos;
}

holder::contract::DocumentRevision current_extraction_revision(
    holder::git::GitRepo& git,
    const std::string& extraction_id
) {
  using namespace holder::contract;
  if (!valid_extraction_id(extraction_id)) throw InvalidArgument("Invalid source extraction ID");
  auto revision = git.current_blob_revision(resource_rel_path(extraction_id));
  if (!revision) throw NotFound("No saved extraction revision");
  return {extraction_id, std::move(*revision)};
}

static holder::model::Resource read_extraction_manifest_at(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
) {
  using namespace holder::contract;
  if (!valid_extraction_reference(source))
    throw InvalidArgument("Source must have a resource ID and full lowercase Git commit ID");
  if (!git.head_contains_commit(source.revision_oid))
    throw NotFound("Source extraction revision not found in this project");
  auto raw = git.read_blob_at(source.revision_oid, resource_rel_path(source.resource_id));
  if (!raw) throw NotFound("Source extraction not found at the selected revision");
  if (project.privacy_mode == "encrypted_git") {
    if (!project.project_key_id || project.project_key_id->empty())
      throw KeyMissing("Encrypted project is missing its project key ID");
    *raw = holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, *raw);
  }
  const auto saved = parse_resource_manifest_metadata(*raw);
  if (saved.resource_id != source.resource_id || saved.project_id != project.project_id)
    throw NotFound("Source extraction not found at the selected revision");
  return saved;
}

holder::contract::ExtractionSource read_extraction_source_revision(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
) {
  const auto saved = read_extraction_manifest_at(git, project, source);
  const auto& metadata = saved.metadata;
  holder::contract::ExtractionSource asset{
      field(metadata, source_resource),
      field(metadata, source_asset),
      field(metadata, source_hash)
  };
  if (saved.type != "extraction" || asset.resource_id.size() < 4 || asset.asset_id.empty() ||
      asset.plaintext_sha256.size() != 64)
    throw holder::contract::NotFound("No readable extraction source at the selected revision");
  return asset;
}

holder::contract::Extraction read_extraction_revision(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
) {
  auto extraction = decode_extraction(read_extraction_manifest_at(git, project, source));
  if (!extraction)
    throw holder::contract::NotFound("No readable extraction at the selected revision");
  return std::move(*extraction);
}

} // namespace holder::resource
