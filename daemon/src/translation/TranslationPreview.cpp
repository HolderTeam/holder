#include "translation/TranslationPreview.h"

#include "api/CoreErrors.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "project/ProjectRepo.h"
#include "resource/ExtractionStore.h"
#include "translation/LanguageAction.h"
#include "translation/LanguageDetection.h"
#include "translation/TranslationText.h"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace holder::translation {
namespace {

bool blank(std::string_view text) {
  return text.find_first_not_of(" \t\r\n\f\v") == std::string_view::npos;
}

} // namespace

SentenceTooLong::SentenceTooLong(int page, std::size_t token_limit)
    : std::runtime_error(
          "Page " + std::to_string(page) + " contains a sentence that exceeds the " +
          std::to_string(token_limit) + "-token limit."
      ) {}

PinnedTranslationSource pin_translation_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::optional<std::string>& source_language,
    const std::string& target_language
) {
  if ((source_language && blank(*source_language)) || blank(target_language))
    throw holder::contract::InvalidArgument("Language tags must contain text");
  return holder::contract::with_contract_errors([&] {
    holder::project::ProjectRepo projects(db);
    const auto project = projects.get(project_id);
    if (!project) throw holder::contract::NotFound("Project not found");
    const auto mutex = holder::git::repo_mutex_for(project->root_path);
    const std::lock_guard lock(*mutex);
    const auto current = projects.get(project_id);
    if (!current || current->root_path != project->root_path)
      throw holder::contract::NotFound("Project not found");
    const auto resource = holder::resource::ResourceRepo(db).get(extraction_id);
    if (!resource || resource->project_id != project_id || resource->type != "extraction")
      throw holder::contract::NotFound("Saved extraction not found in this project");

    holder::git::GitRepo git;
    git.open_existing(current->root_path);
    auto reference = holder::resource::current_extraction_revision(git, extraction_id);
    auto extraction = holder::resource::read_extraction_revision(git, *current, reference);
    if (std::ranges::all_of(extraction.pages, [](const auto& page) {
          return blank(page.text);
        }))
      throw holder::contract::InvalidArgument("Saved extraction contains no text to translate");
    return PinnedTranslationSource{
        std::move(reference),
        std::move(extraction.pages),
        source_language,
        target_language
    };
  });
}

holder::contract::NewTranslation prepare_translation(
    PinnedTranslationSource source,
    const TranslateSegments& translate,
    const std::atomic<bool>& stop,
    api::PlanningTrace* trace
) {
  std::vector<TranslationSegment> segments;
  for (const auto& page : source.pages) {
    if (!blank(page.text)) segments.push_back({page.page_number, page.text});
  }
  if (segments.empty())
    throw holder::contract::InvalidArgument("Saved extraction contains no text to translate");

  if (!source.source_language) {
    source.source_language = resolve_source_language(source.pages, stop, trace);
    const auto target = std::string_view(source.target_language);
    if (*source.source_language == target.substr(0, target.find('-')))
      throw SourceLanguageError("The source text already appears to be in the target language.");
  }
  // Keep views into both the pinned pages and the prepared copies stable
  // until the engine returns. Detection above always uses the raw extraction.
  std::vector<std::string> prepared;
  prepared.reserve(segments.size());
  for (auto& segment : segments) {
    if (stop.load()) throw std::runtime_error("Translation cancelled");
    if (auto text = reflow_prose(segment.text, *source.source_language)) {
      segment.original_text = segment.text;
      segment.text = prepared.emplace_back(std::move(*text));
    }
  }
  auto result = translate(segments, *source.source_language, source.target_language, stop);
  if (result.text.size() != segments.size() || std::ranges::any_of(result.text, blank))
    throw std::runtime_error("Translation engine returned incomplete segments");
  if (blank(result.provenance.processor) || blank(result.provenance.processor_version))
    throw std::runtime_error("Translation engine returned incomplete provenance");

  result.provenance.source_language = std::move(source.source_language);
  holder::contract::NewTranslation preview{
      std::move(source.revision),
      std::move(source.target_language),
      {},
      std::move(result.provenance)
  };
  preview.pages.reserve(source.pages.size());
  std::size_t segment = 0;
  for (auto& page : source.pages) {
    auto text = blank(page.text) ? std::move(page.text) : std::move(result.text[segment++]);
    preview.pages.push_back({page.page_number, std::move(text)});
  }
  return preview;
}

} // namespace holder::translation
