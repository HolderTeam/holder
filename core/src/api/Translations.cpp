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

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace holder::contract {
namespace {

constexpr auto source_id = "translation.source.resource_id";
constexpr auto source_commit = "translation.source.revision_oid";
constexpr auto source_asset = "translation.source.asset_id";
constexpr auto language = "translation.target_language";
constexpr auto pages = "translation.pages";
constexpr auto processor = "translation.processor";
constexpr auto processor_version = "translation.processor_version";
constexpr auto model = "translation.model";
constexpr auto instructions = "translation.instructions";
constexpr auto source_language = "translation.source_language";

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

ExtractionSource validate_source(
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
  return std::move(extraction.source);
}

} // namespace

Translation create_translation(
    holder_context& context,
    std::string project_id,
    const NewTranslation& translation
) {
  return with_contract_errors([&] {
    holder::project::ProjectRepo projects(context.db);
    const auto project = projects.get(project_id);
    if (!project) throw NotFound("Project not found");
    holder::git::RealGitOps local_git;
    auto& git = context.git ? *context.git : local_git;
    const auto guard = git.lock_operation(project->root_path);
    const auto current = projects.get(project_id);
    if (!current || current->root_path != project->root_path) throw NotFound("Project not found");
    const auto asset = validate_source(*current, translation);

    const auto id = holder::identity::uuid_v4();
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
          {source_asset, {asset.asset_id}},
          {language, {translation.target_language}},
          {"translation.save_order", {std::to_string(save_order)}},
          {processor, {translation.provenance.processor}},
          {processor_version, {translation.provenance.processor_version}}},
         time,
         time},
        {}
    };
    auto& metadata = bundle.resource.metadata;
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

std::vector<TranslationReference> list_asset_translations(
    holder_context& context,
    std::string project_id,
    const ExtractionSource& source
) {
  return with_contract_errors([&] {
    const auto project = holder::project::ProjectRepo(context.db).get(project_id);
    if (!project) throw NotFound("Project not found");
    const auto asset_lookup = holder::resource::find_resource_asset(
        context.db,
        source.resource_id,
        source.asset_id,
        project_id
    );
    const auto* selected = std::get_if<holder::resource::SelectedAsset>(&asset_lookup);
    if (!selected) throw NotFound("Asset not found in this project");
    if (selected->asset.plaintext_sha256 != source.plaintext_sha256)
      return std::vector<TranslationReference>{};

    const auto candidates = holder::resource::ResourceRepo(context.db)
                                .translation_sources_for_asset(project_id, source.asset_id);
    std::vector<TranslationReference> result;
    if (candidates.empty()) return result;

    holder::git::GitRepo repo;
    repo.open_existing(project->root_path);
    std::map<std::pair<std::string, std::string>, bool> matches;
    for (const auto& candidate : candidates) {
      const auto [match, added] =
          matches.try_emplace(std::pair{candidate.extraction_id, candidate.revision_oid}, false);
      if (added) {
        try {
          const auto pinned = holder::resource::read_extraction_source_revision(
              repo,
              *project,
              {candidate.extraction_id, candidate.revision_oid}
          );
          match->second = pinned.resource_id == source.resource_id &&
                          pinned.asset_id == source.asset_id &&
                          pinned.plaintext_sha256 == source.plaintext_sha256;
        } catch (const std::runtime_error&) {
          // A missing or unreadable pinned revision cannot establish the PDF identity.
        } catch (const nlohmann::json::exception&) {
          // A synced manifest can be malformed without affecting other translations.
        }
      }
      if (match->second) result.push_back({candidate.translation_id});
    }
    return result;
  });
}

} // namespace holder::contract
