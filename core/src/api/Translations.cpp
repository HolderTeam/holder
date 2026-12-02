#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "card/CardMutation.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/ExtractionStore.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceStore.h"

#include <limits>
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

bool valid_source_reference(const DocumentRevision& source) {
  constexpr auto id_characters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
  return source.resource_id.size() >= 4 &&
         source.resource_id.find_first_not_of(id_characters) == std::string::npos &&
         source.revision_oid.size() == 40 &&
         source.revision_oid.find_first_not_of("0123456789abcdef") == std::string::npos;
}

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

void validate_source(const holder::model::Project& project, const NewTranslation& translation) {
  const auto& source = translation.source;
  if (!valid_source_reference(source))
    throw InvalidArgument("Source must have a resource ID and full lowercase Git commit ID");
  holder::git::GitRepo repo;
  repo.open_existing(project.root_path);
  if (!repo.head_contains_commit(source.revision_oid))
    throw NotFound("Source extraction revision not found in this project");
  auto raw = repo.read_blob_at(
      source.revision_oid,
      holder::resource::resource_rel_path(source.resource_id)
  );
  if (!raw) throw NotFound("Source extraction not found at the selected revision");
  if (project.privacy_mode == "encrypted_git") {
    if (!project.project_key_id || project.project_key_id->empty())
      throw KeyMissing("Encrypted project is missing its project key ID");
    *raw = holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, *raw);
  }
  const auto saved = holder::resource::parse_resource_manifest_metadata(*raw);
  if (saved.resource_id != source.resource_id || saved.project_id != project.project_id)
    throw NotFound("Source extraction not found at the selected revision");
  const auto extraction = holder::resource::decode_extraction(saved);
  if (!extraction) throw NotFound("No readable extraction at the selected revision");
  if (translation.pages.size() != extraction->pages.size())
    throw InvalidArgument("Translated pages must match the source pages in order");
  for (std::size_t index = 0; index < translation.pages.size(); ++index) {
    if (translation.pages[index].source_page_number != extraction->pages[index].page_number)
      throw InvalidArgument("Translated pages must match the source pages in order");
  }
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
    validate_source(*current, translation);

    const auto id = holder::identity::uuid_v4();
    const auto time = now_epoch_seconds();
    holder::model::ResourceBundle bundle{
        {id,
         project_id,
         holder::resource::translation_resource_type,
         "PDF translation",
         {{source_id, {translation.source.resource_id}},
          {source_commit, {translation.source.revision_oid}},
          {language, {translation.target_language}},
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
    holder::resource::ResourceRepo(context.db).put_bundle(bundle);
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
       field(metadata, instructions)}
  };
  if (!valid_source_reference(value.source))
    throw DataCorrupted("Invalid saved translation source reference");
  if (value.target_language.empty())
    throw DataCorrupted("Invalid saved translation target language");
  std::int32_t page_number = 0;
  for (const auto& page : text->second)
    value.pages.push_back({++page_number, page});
  return Translation{std::move(value), resource_id, project_id, saved->created_at};
}

} // namespace holder::contract
