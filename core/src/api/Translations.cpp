#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "card/CardMutation.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/AssetLookup.h"
#include "resource/DocumentTitle.h"
#include "resource/ExtractionStore.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceStore.h"
#include "resource/TranslationStore.h"
#include "text/Ascii.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <limits>
#include <map>
#include <openssl/sha.h>
#include <stdexcept>
#include <utility>

namespace holder::contract {
namespace {

constexpr auto source_id = "translation.source.resource_id";
constexpr auto source_commit = "translation.source.revision_oid";
constexpr auto source_asset = "translation.source.asset_id";
constexpr auto language = "translation.target_language";
constexpr auto pages = "translation.pages";
constexpr auto title = "translation.title";
constexpr auto title_source = "translation.title_source";
constexpr auto unclassified_pages = "translation.unclassified_pages";
constexpr auto processor = "translation.processor";
constexpr auto processor_version = "translation.processor_version";
constexpr auto model = "translation.model";
constexpr auto instructions = "translation.instructions";
constexpr auto source_language = "translation.source_language";
constexpr auto automatic_key = "translation.automatic";
constexpr auto attachment_resource = "translation.attachment.resource_id";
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

std::optional<DocumentTitle> current_document_title(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id
) {
  holder::resource::ResourceRepo resources(db);
  const auto saved = resources.get(extraction_id);
  if (!saved || saved->project_id != project_id) return std::nullopt;
  const auto extraction = holder::resource::decode_extraction(*saved);
  if (!extraction) return std::nullopt;
  const auto owner = resources.get_bundle(extraction->source.resource_id);
  if (!owner || owner->resource.project_id != project_id) return extraction->title;
  return holder::resource::effective_document_title(*owner, *extraction);
}

Extraction validate_source(
    const holder::model::Project& project,
    const NewTranslation& translation
) {
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  auto extraction = holder::resource::read_extraction_revision(repo, project, translation.source);
  if (translation.pages.size() != extraction.pages.size())
    throw InvalidArgument("Translated pages must match the source pages in order");
  for (std::size_t index = 0; index < translation.pages.size(); ++index) {
    if (translation.pages[index].source_page_number != extraction.pages[index].page_number)
      throw InvalidArgument("Translated pages must match the source pages in order");
    if (translation.pages[index].language_unclassified.value_or(false) &&
        translation.pages[index].text != extraction.pages[index].text)
      throw InvalidArgument("A page with inconclusive language detection must keep its source text"
      );
  }
  return extraction;
}

// The same extraction and language give the same ID on every device. Language tags ignore
// case (RFC 5646), so "EN" and "en" share one. English keeps the key the desktop has always used.
std::string automatic_id(
    const std::string& project,
    const std::string& extraction,
    const std::string& target,
    bool suppressed = false
) {
  std::string tag = target;
  std::ranges::transform(tag, tag.begin(), [](unsigned char ch) {
    return static_cast<char>(holder::text::ascii::to_lower(ch));
  });
  const auto key = std::string(
                       suppressed ? "holder.translation.suppressed." : "holder.translation."
                   ) +
                   tag + "\n" + project + "\n" + extraction;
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

std::optional<std::string> extraction_blob(
    holder::git::GitRepo& repo,
    const DocumentRevision& revision
) {
  if (!holder::resource::valid_extraction_reference(revision)) return std::nullopt;
  try {
    return repo.blob_oid_at(
        revision.revision_oid,
        holder::resource::resource_rel_path(revision.resource_id)
    );
  } catch (const std::runtime_error&) {
    // Saved translations remain listable when historical Git objects are unavailable.
    return std::nullopt;
  }
}

std::optional<std::string> current_extraction_blob(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& extraction_id
) {
  try {
    repo.open_existing(path_from_utf8(project.root_path));
    const auto head = repo.head_oid();
    if (head) return extraction_blob(repo, {extraction_id, *head});
  } catch (const std::runtime_error&) {
    // The checkout may be unavailable while the indexed translations are still readable.
  }
  return std::nullopt;
}

// RFC 5646's conventional case: "en", "pt-BR", "zh-Hant". Tags are saved this way, so every
// reader can compare them exactly.
std::string canonical_language_tag(std::string tag) {
  std::size_t start = 0;
  bool first = true;
  bool extension = false;
  while (start <= tag.size()) {
    const auto end = std::min(tag.find('-', start), tag.size());
    const auto length = end - start;
    for (auto i = start; i < end; ++i) {
      const auto ch = static_cast<unsigned char>(tag[i]);
      const bool upper = !first && !extension && (length == 2 || (length == 4 && i == start));
      tag[i] = static_cast<char>(
          upper ? holder::text::ascii::to_upper(ch) : holder::text::ascii::to_lower(ch)
      );
    }
    if (length == 1) extension = true;
    first = false;
    start = end + 1;
  }
  return tag;
}

NewTranslation with_canonical_tags(NewTranslation translation) {
  translation.target_language = canonical_language_tag(std::move(translation.target_language));
  if (translation.provenance.source_language)
    translation.provenance.source_language = canonical_language_tag(
        std::move(*translation.provenance.source_language)
    );
  return translation;
}

std::optional<Translation> save_translation(
    holder_context& context,
    const std::string& project_id,
    const NewTranslation& requested,
    bool automatic
) {
  auto translation = with_canonical_tags(requested);
  for (auto& page : translation.pages) {
    if (page.language_unclassified == false) page.language_unclassified.reset();
  }
  return with_contract_errors([&]() -> std::optional<Translation> {
    holder::project::ProjectRepo projects(context.db);
    const auto project = projects.get(project_id);
    if (!project) throw NotFound("Project not found");
    holder::git::RealGitOps local_git;
    auto& git = context.git ? *context.git : local_git;
    const auto guard = git.lock_operation(path_from_utf8(project->root_path));
    const auto current = projects.get(project_id);
    if (!current || current->root_path != project->root_path) throw NotFound("Project not found");
    if (automatic) {
      const auto source = holder::resource::automatic_translation_source(
          context.db,
          project_id,
          translation.source.resource_id,
          translation.target_language
      );
      if (!source || source->revision_oid != translation.source.revision_oid) return std::nullopt;
    }
    const auto extraction = validate_source(*current, translation);
    auto effective_title = extraction.title;
    if (const auto owner =
            holder::resource::ResourceRepo(context.db).get_bundle(extraction.source.resource_id);
        owner && owner->resource.project_id == project_id)
      effective_title = holder::resource::effective_document_title(*owner, extraction);
    if (!translation.source_title && extraction.title)
      translation.source_title = extraction.title->text;
    if (!translation.title || !effective_title ||
        translation.source_title != effective_title->text ||
        translation.title->find_first_not_of(" \t\r\n") == std::string::npos) {
      translation.title.reset();
      translation.source_title.reset();
    }

    const auto id =
        automatic
            ? automatic_id(project_id, translation.source.resource_id, translation.target_language)
            : holder::identity::uuid_v4();
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto time = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    holder::resource::ResourceRepo resources(context.db);
    const auto previous = automatic ? resources.get(id) : std::nullopt;
    if (previous && (previous->project_id != project_id ||
                     !holder::resource::automatic_translation_suppression_id(*previous)))
      throw DataCorrupted("Automatic translation ID is already in use");
    const auto created_at = previous ? previous->created_at : time;
    const auto previous_order = resources.latest_translation_save_order(project_id);
    if (previous_order == std::numeric_limits<std::int64_t>::max())
      throw DataCorrupted("Invalid saved translation order");
    // Persist the order in the resource so Git sync and index rebuilds keep it.
    const auto save_order = std::max<std::int64_t>(micros, previous_order + 1);
    holder::model::ResourceBundle bundle{
        {id,
         project_id,
         holder::resource::translation_resource_type,
         previous ? previous->label : "PDF translation",
         {{source_id, {translation.source.resource_id}},
          {source_commit, {translation.source.revision_oid}},
          {source_asset, {extraction.source.asset_id}},
          {language, {translation.target_language}},
          {"translation.save_order", {std::to_string(save_order)}},
          {processor, {translation.provenance.processor}},
          {processor_version, {translation.provenance.processor_version}}},
         created_at,
         time},
        {}
    };
    auto& metadata = bundle.resource.metadata;
    if (translation.title) {
      metadata[title] = {*translation.title};
      metadata[title_source] = {*translation.source_title};
    }
    if (holder::resource::translatable_operation(extraction.provenance.operation)) {
      metadata[attachment_resource] = {extraction.source.resource_id};
      metadata[attachment_hash] = {extraction.source.plaintext_sha256};
    }
    if (automatic) metadata[automatic_key] = {"true"};
    if (translation.provenance.model) metadata[model] = {*translation.provenance.model};
    if (translation.provenance.instructions)
      metadata[instructions] = {*translation.provenance.instructions};
    if (translation.provenance.source_language)
      metadata[source_language] = {*translation.provenance.source_language};
    for (const auto& page : translation.pages) {
      metadata[pages].push_back(page.text);
      if (page.language_unclassified.value_or(false))
        metadata[unclassified_pages].push_back(std::to_string(page.source_page_number));
    }

    auto encoded = holder::resource::render_resource_manifest(bundle);
    if (current->privacy_mode == "encrypted_git") {
      encoded =
          holder::privacy::encrypt_project_blob(project_id, *current->project_key_id, encoded);
    }
    git.open_for_writing(path_from_utf8(current->root_path));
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
    return Translation{
        translation,
        id,
        project_id,
        created_at,
        effective_title ? std::optional{effective_title->text} : std::nullopt
    };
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
       field(metadata, source_language)},
      field(metadata, title),
      field(metadata, title_source)
  };
  if (!holder::resource::valid_extraction_reference(value.source))
    throw DataCorrupted("Invalid saved translation source reference");
  if (value.target_language.empty())
    throw DataCorrupted("Invalid saved translation target language");
  if (value.provenance.source_language && value.provenance.source_language->empty())
    throw DataCorrupted("Invalid saved translation source language");
  std::int32_t page_number = 0;
  for (const auto& page : text->second)
    value.pages.push_back({++page_number, page, std::nullopt});
  if (const auto unclassified = metadata.find(unclassified_pages); unclassified != metadata.end()) {
    for (const auto& entry : unclassified->second) {
      const auto end = entry.data() + entry.size();
      std::int32_t number = 0;
      const auto parsed = std::from_chars(entry.data(), end, number);
      if (parsed.ec != std::errc{} || parsed.ptr != end || number < 1 || number > page_number)
        throw DataCorrupted("Invalid unclassified translation page number");
      value.pages[static_cast<std::size_t>(number - 1)].language_unclassified = true;
    }
  }
  const auto current = current_document_title(context.db, project_id, value.source.resource_id);
  auto original = current ? std::optional{current->text} : std::nullopt;
  if (!original || value.source_title != original) value.title.reset();
  return Translation{
      std::move(value),
      resource_id,
      project_id,
      saved->created_at,
      std::move(original)
  };
}

std::vector<TranslationReference> list_extraction_translations(
    holder_context& context,
    std::string project_id,
    std::string extraction_id,
    std::string target_language
) {
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("Project not found");
  const holder::resource::ResourceRepo resources(context.db);
  auto saved = resources.list_translations(project_id, extraction_id, target_language);
  if (saved.empty()) return {};
  holder::git::GitRepo repo;
  const auto current = current_extraction_blob(repo, *project, extraction_id);
  using Preference = std::pair<bool, bool>;
  std::vector<std::pair<Preference, TranslationReference>> ranked;
  ranked.reserve(saved.size());
  for (auto& translation : saved) {
    const auto pinned = current
                            ? extraction_blob(repo, {extraction_id, translation.source_revision})
                            : std::nullopt;
    const auto source_is_current = pinned ? std::optional{pinned == current} : std::nullopt;
    ranked.emplace_back(
        Preference{!source_is_current.value_or(false), translation.automatic},
        TranslationReference{
            std::move(translation.resource_id),
            std::move(translation.label),
            translation.created_at,
            translation.automatic,
            source_is_current
        }
    );
  }
  std::ranges::stable_sort(ranked, {}, [](const auto& entry) {
    return entry.first;
  });
  std::vector<TranslationReference> result;
  result.reserve(ranked.size());
  for (auto& entry : ranked)
    result.push_back(std::move(entry.second));
  return result;
}

PinnedExtraction pin_extraction(
    holder_context& context,
    std::string project_id,
    std::string extraction_id
) {
  return with_contract_errors([&] {
    const auto project = holder::project::ProjectRepo(context.db).get(project_id);
    if (!project) throw NotFound("Project not found");
    holder::git::GitRepo repo;
    repo.open_existing(path_from_utf8(project->root_path));
    // One commit for both the reference and the text, so a concurrent save cannot split them.
    auto source = holder::resource::current_extraction_revision(repo, extraction_id);
    auto extraction = holder::resource::read_extraction_revision(repo, *project, source);
    if (const auto owner =
            holder::resource::ResourceRepo(context.db).get_bundle(extraction.source.resource_id);
        owner && owner->resource.project_id == project_id)
      extraction.title = holder::resource::effective_document_title(*owner, extraction);
    // C clients read text up to the first NUL. Refuse rather than pin text they cannot see.
    for (const auto& page : extraction.pages) {
      if (page.text.find('\0') != std::string::npos)
        throw DataCorrupted("Saved extraction text contains a NUL character");
    }
    return PinnedExtraction{
        std::move(source),
        std::move(extraction.pages),
        extraction.title ? std::optional{std::move(extraction.title->text)} : std::nullopt
    };
  });
}

AutomaticTranslationSource pending_automatic_translation(
    holder_context& context,
    std::string project_id,
    std::string extraction_id,
    std::string target_language
) {
  return with_contract_errors([&] {
    if (!holder::project::ProjectRepo(context.db).get(project_id))
      throw NotFound("Project not found");
    const auto candidate = holder::resource::automatic_translation_source(
        context.db,
        project_id,
        extraction_id,
        target_language
    );
    if (!candidate) return AutomaticTranslationSource{};
    auto pinned = pin_extraction(context, project_id, extraction_id);
    // A save between the check and the pin moves the text on; the next pass picks it up.
    if (pinned.source.revision_oid != candidate->revision_oid) return AutomaticTranslationSource{};
    return AutomaticTranslationSource{std::move(pinned)};
  });
}

AutomaticTranslationSave save_automatic_translation(
    holder_context& context,
    std::string project_id,
    const NewTranslation& translation
) {
  return AutomaticTranslationSave{save_translation(context, project_id, translation, true)};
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
    repo.open_existing(path_from_utf8(project->root_path));
    const auto head = repo.head_oid();
    struct Match {
      bool same_attachment = false;
      std::optional<bool> source_is_current;
    };
    std::map<std::pair<std::string, std::string>, Match> matches;
    for (const auto& candidate : candidates) {
      const auto key = std::pair{candidate.extraction_id, candidate.revision_oid};
      const auto [match, added] = matches.try_emplace(key);
      if (added) {
        try {
          const auto pinned = holder::resource::read_extraction_source_revision(
              repo,
              *project,
              {candidate.extraction_id, candidate.revision_oid}
          );
          auto& resolved = match->second;
          resolved.same_attachment = pinned.resource_id == source.resource_id &&
                                     pinned.asset_id == source.asset_id &&
                                     pinned.plaintext_sha256 == source.plaintext_sha256;
          if (resolved.same_attachment && head) {
            const auto current = extraction_blob(repo, {candidate.extraction_id, *head});
            const auto blob =
                extraction_blob(repo, {candidate.extraction_id, candidate.revision_oid});
            if (current && blob) resolved.source_is_current = current == blob;
          }
        } catch (const std::runtime_error&) {
          // A missing or unreadable pinned revision cannot establish the PDF identity.
        } catch (const nlohmann::json::exception&) {
          // A synced manifest can be malformed without affecting other translations.
        }
      }
      if (match->second.same_attachment) {
        result.push_back(
            {candidate.translation_id,
             candidate.label,
             candidate.created_at,
             candidate.automatic,
             match->second.source_is_current}
        );
      }
    }
    return result;
  });
}

} // namespace holder::contract

namespace holder::resource {

std::optional<holder::contract::ExtractionSource> pdf_translation_attachment(
    const holder::model::Resource& translation
) {
  if (translation.type != translation_resource_type) return std::nullopt;
  using namespace holder::contract;
  try {
    const auto resource = field(translation.metadata, attachment_resource);
    const auto asset = field(translation.metadata, source_asset);
    const auto hash = field(translation.metadata, attachment_hash);
    if (resource && asset && hash) return ExtractionSource{*resource, *asset, *hash};
  } catch (const DataCorrupted&) {
    // Rebuildable search can omit a translation whose metadata is malformed.
  }
  return std::nullopt;
}

bool translatable_operation(const std::string& operation) {
  // Embedded PDF text, and PDF pages read by OCR.
  return operation == "pdf_embedded_text" || operation == image_ocr_operation;
}

std::optional<holder::contract::DocumentRevision> automatic_translation_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::string& target_language
) {
  ResourceRepo resources(db);
  const auto source = resources.get(extraction_id);
  if (!source || source->project_id != project_id || source->type != "extraction" ||
      source->metadata.contains("extraction.ocr.deferred_page_numbers") ||
      resources.contains(
          holder::contract::automatic_id(project_id, extraction_id, target_language, true)
      ))
    return std::nullopt;
  const auto extraction = decode_extraction(*source);
  if (!extraction || !translatable_operation(extraction->provenance.operation)) return std::nullopt;
  const auto lookup = find_resource_asset(
      db,
      extraction->source.resource_id,
      extraction->source.asset_id,
      project_id
  );
  const auto* source_asset = std::get_if<SelectedAsset>(&lookup);
  if (!source_asset || source_asset->asset.media_type != "application/pdf" ||
      source_asset->asset.plaintext_sha256 != extraction->source.plaintext_sha256)
    return std::nullopt;

  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project) return std::nullopt;
  holder::git::GitRepo repo;
  const auto current = holder::contract::current_extraction_blob(repo, *project, extraction_id);
  if (!current || std::ranges::any_of(
                      resources.list_translations(project_id, extraction_id, target_language),
                      [&](const auto& translation) {
                        return holder::contract::extraction_blob(
                                   repo,
                                   {extraction_id, translation.source_revision}
                               ) == current;
                      }
                  ))
    return std::nullopt;
  return current_extraction_revision(repo, extraction_id);
}

void save_automatic_translation(
    holder_context& context,
    const std::string& project_id,
    const holder::contract::NewTranslation& translation
) {
  holder::contract::save_translation(context, project_id, translation, true);
}

std::vector<TranslationTitleRefresh> pending_translation_titles(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id
) {
  using namespace holder::contract;
  ResourceRepo resources(db);
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  const auto saved = resources.get(extraction_id);
  if (!project || !saved || saved->project_id != project_id) return {};
  const auto extraction = decode_extraction(*saved);
  if (!extraction) return {};
  const auto original = current_document_title(db, project_id, extraction_id);
  if (!original) return {};
  holder::git::GitRepo git;
  const auto current = current_extraction_blob(git, *project, extraction_id);
  if (!current) return {};

  std::vector<TranslationTitleRefresh> result;
  for (const auto& translated :
       resources.translation_sources_for_asset(project_id, extraction->source.asset_id)) {
    if (translated.extraction_id != extraction_id) continue;
    const DocumentRevision source{extraction_id, translated.revision_oid};
    if (extraction_blob(git, source) != current) continue;
    const auto resource = resources.get(translated.translation_id);
    if (!resource) continue;
    const auto target = field(resource->metadata, language);
    if (!target || target->empty()) continue;
    if (field(resource->metadata, title_source) == original->text &&
        field(resource->metadata, title))
      continue;
    result.push_back({translated.translation_id, source, original->text, *target});
  }
  return result;
}

bool save_translation_title(
    holder_context& context,
    const std::string& project_id,
    const TranslationTitleRefresh& refresh,
    const std::string& translated_title
) {
  using namespace holder::contract;
  if (translated_title.find_first_not_of(" \t\r\n") == std::string::npos) return false;
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) return false;
  holder::git::RealGitOps local_git;
  auto& git_ops = context.git ? *context.git : local_git;
  const auto lock = git_ops.lock_operation(path_from_utf8(project->root_path));
  const auto current_project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!current_project || current_project->root_path != project->root_path) return false;
  auto saved = ResourceRepo(context.db).get(refresh.translation_id);
  if (!saved || saved->project_id != project_id || saved->type != translation_resource_type)
    return false;
  auto& metadata = saved->metadata;
  if (field(metadata, source_id) != refresh.source.resource_id ||
      field(metadata, source_commit) != refresh.source.revision_oid ||
      field(metadata, language) != refresh.target_language ||
      (field(metadata, title_source) == refresh.source_title && field(metadata, title)))
    return false;
  const auto original = current_document_title(context.db, project_id, refresh.source.resource_id);
  if (!original || original->text != refresh.source_title) return false;
  holder::git::GitRepo git;
  const auto current = current_extraction_blob(git, *current_project, refresh.source.resource_id);
  if (!current || extraction_blob(git, refresh.source) != current) return false;

  metadata[title] = {translated_title};
  metadata[title_source] = {refresh.source_title};
  ResourceStore(context.db, nullptr, &git_ops)
      .restore_metadata(*saved, "Refresh PDF translation title");
  return true;
}

std::vector<std::pair<std::string, std::string>> translation_ids_after_move(
    const std::string& from_project,
    const std::string& from_extraction,
    const std::string& to_project,
    const std::string& to_extraction,
    const std::string& language
) {
  using holder::contract::automatic_id;
  return {
      {automatic_id(from_project, from_extraction, language),
       automatic_id(to_project, to_extraction, language)},
      {automatic_id(from_project, from_extraction, language, true),
       automatic_id(to_project, to_extraction, language, true)},
  };
}

std::optional<std::string> translation_language(const holder::model::Resource& translation) {
  if (translation.type != translation_resource_type) return std::nullopt;
  const auto found = translation.metadata.find(holder::contract::language);
  if (found == translation.metadata.end() || found->second.size() != 1) return std::nullopt;
  return found->second.front();
}

std::optional<holder::contract::DocumentRevision> translation_source(
    const holder::model::Resource& translation
) {
  if (translation.type != translation_resource_type) return std::nullopt;
  const auto id = translation.metadata.find(holder::contract::source_id);
  const auto revision = translation.metadata.find(holder::contract::source_commit);
  if (id == translation.metadata.end() || id->second.size() != 1 ||
      revision == translation.metadata.end() || revision->second.size() != 1)
    return std::nullopt;
  return holder::contract::DocumentRevision{id->second.front(), revision->second.front()};
}

void set_translation_revision(holder::model::Resource& translation, const std::string& revision) {
  translation.metadata[holder::contract::source_commit] = {revision};
}

std::optional<std::string> automatic_translation_suppression_id(
    const holder::model::Resource& translation
) {
  if (translation.type != translation_resource_type) return std::nullopt;
  const auto automatic = translation.metadata.find(holder::contract::automatic_key);
  if (automatic == translation.metadata.end() || automatic->second.size() != 1 ||
      automatic->second.front() != "true")
    return std::nullopt;
  const auto source = translation.metadata.find(holder::contract::source_id);
  const auto target = translation.metadata.find(holder::contract::language);
  if (source == translation.metadata.end() || source->second.size() != 1 ||
      source->second.front().empty() || target == translation.metadata.end() ||
      target->second.size() != 1 || target->second.front().empty())
    return std::nullopt;
  return holder::contract::automatic_id(
      translation.project_id,
      source->second.front(),
      target->second.front(),
      true
  );
}

std::optional<holder::model::ResourceBundle> automatic_translation_deletion_record(
    const holder::model::Resource& translation,
    long long now
) {
  auto id = automatic_translation_suppression_id(translation);
  if (!id) return std::nullopt;
  return holder::model::ResourceBundle{
      {std::move(*id),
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
