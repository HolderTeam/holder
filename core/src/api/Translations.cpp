#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "card/CardMutation.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/AssetLookup.h"
#include "resource/ExtractionStore.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceStore.h"
#include "resource/TranslationStore.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <openssl/sha.h>
#include <utility>

namespace holder::contract {
namespace {

constexpr auto source_id = "translation.source.resource_id";
constexpr auto source_commit = "translation.source.revision_oid";
constexpr auto language = "translation.target_language";
constexpr auto pages = "translation.pages";
constexpr auto processor = "translation.processor";
constexpr auto processor_version = "translation.processor_version";
constexpr auto model = "translation.model";
constexpr auto instructions = "translation.instructions";
constexpr auto source_language = "translation.source_language";
constexpr auto automatic_key = "translation.automatic";
constexpr auto attachment_resource = "translation.attachment.resource_id";
constexpr auto attachment_asset = "translation.attachment.asset_id";
constexpr auto attachment_hash = "translation.attachment.plaintext_sha256";

std::optional<std::string> field(const holder::model::ResourceMetadata& metadata, const char* key) {
  const auto it = metadata.find(key);
  if (it == metadata.end()) return std::nullopt;
  if (it->second.size() != 1) throw DataCorrupted("Invalid saved translation metadata");
  return it->second.front();
}

std::string required(const holder::model::ResourceMetadata& metadata, const char* key) {
  const auto value = field(metadata, key);
  if (!value) throw DataCorrupted("Missing saved translation metadata");
  return *value;
}

Extraction validate_source(
    const holder::model::Project& project,
    const NewTranslation& translation
) {
  holder::git::GitRepo repo;
  repo.open_existing(project.root_path);
  auto extraction = holder::resource::read_extraction_revision(repo, project, translation.source);
  if (translation.pages.size() != extraction.pages.size())
    throw InvalidArgument("Translated pages must match the source pages in order");
  for (std::size_t index = 0; index < translation.pages.size(); ++index) {
    if (translation.pages[index].source_page_number != extraction.pages[index].page_number)
      throw InvalidArgument("Translated pages must match the source pages in order");
  }
  return extraction;
}

std::string automatic_id(
    const std::string& project,
    const std::string& extraction,
    bool suppressed = false
) {
  const auto key = (suppressed ? "holder.translation.suppressed.en\n" : "holder.translation.en\n") +
                   project + "\n" + extraction;
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(key.data()), key.size(), digest);
  constexpr std::string_view hex = "0123456789abcdef";
  std::string id;
  for (const auto byte : digest) {
    id.push_back(hex[byte >> 4]);
    id.push_back(hex[byte & 0xf]);
  }
  return id;
}

std::optional<Translation> save_translation(
    holder_context& context,
    const std::string& project_id,
    const NewTranslation& translation,
    bool automatic
) {
  return with_contract_errors([&]() -> std::optional<Translation> {
    holder::project::ProjectRepo projects(context.db);
    const auto project = projects.get(project_id);
    if (!project) throw NotFound("Project not found");
    holder::git::RealGitOps local_git;
    auto& git = context.git ? *context.git : local_git;
    const auto guard = git.lock_operation(project->root_path);
    const auto current = projects.get(project_id);
    if (!current || current->root_path != project->root_path) throw NotFound("Project not found");
    if (automatic) {
      if (translation.target_language != "en" || !holder::resource::needs_automatic_translation(
                                                     context.db,
                                                     project_id,
                                                     translation.source.resource_id
                                                 ))
        return std::nullopt;
      holder::git::GitRepo repo;
      repo.open_existing(current->root_path);
      if (holder::resource::current_extraction_revision(repo, translation.source.resource_id)
              .revision_oid != translation.source.revision_oid)
        return std::nullopt;
    }
    const auto extraction = validate_source(*current, translation);

    const auto id = automatic ? automatic_id(project_id, translation.source.resource_id)
                              : holder::identity::uuid_v4();
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto time = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    holder::resource::ResourceRepo resources(context.db);
    const auto previous_order = resources.latest_translation_save_order(project_id);
    if (previous_order == std::numeric_limits<std::int64_t>::max())
      throw DataCorrupted("Invalid saved translation order");
    // Persist the order in the resource so Git sync and index rebuilds keep it.
    const auto save_order = std::max<std::int64_t>(micros, previous_order + 1);
    holder::model::ResourceBundle bundle{
        {id,
         project_id,
         holder::resource::translation_resource_type,
         "PDF translation",
         {{source_id, {translation.source.resource_id}},
          {source_commit, {translation.source.revision_oid}},
          {language, {translation.target_language}},
          {"translation.save_order", {std::to_string(save_order)}},
          {processor, {translation.provenance.processor}},
          {processor_version, {translation.provenance.processor_version}}},
         time,
         time},
        {}
    };
    auto& metadata = bundle.resource.metadata;
    if (extraction.provenance.operation == "pdf_embedded_text") {
      metadata[attachment_resource] = {extraction.source.resource_id};
      metadata[attachment_asset] = {extraction.source.asset_id};
      metadata[attachment_hash] = {extraction.source.plaintext_sha256};
    }
    if (automatic) metadata[automatic_key] = {"true"};
    if (translation.provenance.model) metadata[model] = {*translation.provenance.model};
    if (translation.provenance.instructions)
      metadata[instructions] = {*translation.provenance.instructions};
    if (translation.provenance.source_language)
      metadata[source_language] = {*translation.provenance.source_language};
    for (const auto& page : translation.pages)
      metadata[pages].push_back(page.text);

    auto encoded = holder::resource::render_resource_manifest(bundle);
    if (current->privacy_mode == "encrypted_git") {
      encoded =
          holder::privacy::encrypt_project_blob(project_id, *current->project_key_id, encoded);
    }
    git.open_or_init(current->root_path);
    const auto path = holder::resource::resource_rel_path(id);
    holder::core::RealFs fs;
    holder::platform::Tx tx(context.db);
    resources.put_bundle(bundle);
    holder::card::commit_project_mutation(
        fs,
        git,
        *current,
        tx,
        {path},
        {},
        {{path, std::move(encoded)}},
        "Save PDF translation"
    );
    return Translation{translation, id, project_id, time};
  });
}

} // namespace

Translation create_translation(
    holder_context& context,
    std::string project_id,
    const NewTranslation& translation
) {
  return save_translation(context, project_id, translation, false).value();
}

Translation get_translation(
    holder_context& context,
    std::string project_id,
    std::string resource_id
) {
  const auto saved = holder::resource::ResourceRepo(context.db).get(resource_id);
  if (!saved || saved->project_id != project_id ||
      saved->type != holder::resource::translation_resource_type)
    throw NotFound("Translation not found");
  const auto& metadata = saved->metadata;
  const auto text = metadata.find(pages);
  if (text == metadata.end() || text->second.empty() ||
      std::cmp_greater(text->second.size(), std::numeric_limits<std::int32_t>::max()))
    throw DataCorrupted("Invalid saved translation pages");
  NewTranslation value{
      {required(metadata, source_id), required(metadata, source_commit)},
      required(metadata, language),
      {},
      {required(metadata, processor),
       required(metadata, processor_version),
       field(metadata, model),
       field(metadata, instructions),
       field(metadata, source_language)}
  };
  if (!holder::resource::valid_extraction_reference(value.source))
    throw DataCorrupted("Invalid saved translation source reference");
  if (value.target_language.empty())
    throw DataCorrupted("Invalid saved translation target language");
  if (value.provenance.source_language && value.provenance.source_language->empty())
    throw DataCorrupted("Invalid saved translation source language");
  std::int32_t page_number = 0;
  for (const auto& page : text->second)
    value.pages.push_back({++page_number, page});
  return Translation{std::move(value), resource_id, project_id, saved->created_at};
}

std::vector<TranslationReference> list_extraction_translations(
    holder_context& context,
    std::string project_id,
    std::string extraction_id,
    std::string target_language
) {
  if (!holder::project::ProjectRepo(context.db).get(project_id))
    throw NotFound("Project not found");
  std::vector<TranslationReference> result;
  for (auto& id : holder::resource::ResourceRepo(context.db)
                      .list_translation_ids(project_id, extraction_id, target_language))
    result.push_back({std::move(id)});
  return result;
}

} // namespace holder::contract

namespace holder::resource {

std::optional<holder::contract::ExtractionSource> pdf_translation_attachment(
    holder::platform::Db& db,
    const holder::model::Resource& translation
) {
  if (translation.type != translation_resource_type) return std::nullopt;
  using namespace holder::contract;
  try {
    const auto resource = field(translation.metadata, attachment_resource);
    const auto asset = field(translation.metadata, attachment_asset);
    const auto hash = field(translation.metadata, attachment_hash);
    if (resource && asset && hash) return ExtractionSource{*resource, *asset, *hash};

    // Older translations only keep the pinned extraction. Resolve that revision so a
    // changed or reused extraction ID cannot point search at a different attachment.
    const auto project = holder::project::ProjectRepo(db).get(translation.project_id);
    if (!project) return std::nullopt;
    const auto reference = DocumentRevision{
        required(translation.metadata, source_id),
        required(translation.metadata, source_commit)
    };
    const holder::privacy::ProjectKeyScope keys;
    holder::git::GitRepo repo;
    repo.open_existing(project->root_path);
    auto extraction = read_extraction_revision(repo, *project, reference);
    if (extraction.provenance.operation == "pdf_embedded_text") return std::move(extraction.source);
  } catch (const std::exception&) {
    // Rebuildable search can omit a source whose history or key is unavailable.
  }
  return std::nullopt;
}

bool needs_automatic_translation(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id
) {
  ResourceRepo resources(db);
  const auto source = resources.get(extraction_id);
  if (!source || source->project_id != project_id || source->type != "extraction" ||
      source->metadata.contains("extraction.ocr.deferred_page_numbers"))
    return false;
  const auto extraction = decode_extraction(*source);
  if (!extraction || extraction->provenance.operation != "pdf_embedded_text" ||
      resources.contains(holder::contract::automatic_id(project_id, extraction_id)) ||
      resources.contains(holder::contract::automatic_id(project_id, extraction_id, true)) ||
      !resources.list_translation_ids(project_id, extraction_id, "en").empty())
    return false;
  const auto lookup = find_resource_asset(
      db,
      extraction->source.resource_id,
      extraction->source.asset_id,
      project_id
  );
  const auto* source_asset = std::get_if<SelectedAsset>(&lookup);
  return source_asset && source_asset->asset.media_type == "application/pdf" &&
         source_asset->asset.plaintext_sha256 == extraction->source.plaintext_sha256;
}

void save_automatic_translation(
    holder_context& context,
    const std::string& project_id,
    const holder::contract::NewTranslation& translation
) {
  holder::contract::save_translation(context, project_id, translation, true);
}

std::optional<holder::model::ResourceBundle> automatic_translation_deletion_record(
    const holder::model::Resource& translation,
    long long now
) {
  if (translation.type != translation_resource_type) return std::nullopt;
  const auto source = translation.metadata.find(holder::contract::source_id);
  const auto target = translation.metadata.find(holder::contract::language);
  if (source == translation.metadata.end() || source->second.size() != 1 ||
      source->second.front().empty() || target == translation.metadata.end() ||
      target->second.size() != 1 || target->second.front() != "en")
    return std::nullopt;
  return holder::model::ResourceBundle{
      {holder::contract::automatic_id(translation.project_id, source->second.front(), true),
       translation.project_id,
       translation_suppression_type,
       "Translation suppression",
       {},
       now,
       now},
      {}
  };
}

} // namespace holder::resource
