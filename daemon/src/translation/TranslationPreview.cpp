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

PageTranslationPlan plan_page_translation(
    const PinnedTranslationSource& source,
    const std::atomic<bool>& stop
) {
  SourceLanguageDetector detector;
  PageTranslationPlan plan;
  for (std::size_t i = 0; i < source.pages.size(); ++i) {
    if (stop.load()) return {};
    const auto& page = source.pages[i];
    if (blank(page.text)) continue;
    LanguageDetectionEvidence evidence;
    try {
      auto language =
          detector.detect({&page, 1}, InconclusiveWindows::SkipWithEnglishPreference, evidence);
      if (model_language(language) != model_language(source.target_language))
        plan.batches[std::move(language)].push_back(i);
    } catch (const InconclusiveSourceLanguage&) {
      plan.unclassified_pages.push_back(page.page_number);
    }
  }
  return plan;
}

holder::contract::NewTranslation translate_planned_pages(
    PinnedTranslationSource source,
    const PageTranslationPlan& plan,
    const TranslateSegments& translate,
    const std::atomic<bool>& stop
) {
  holder::contract::NewTranslation result{source.revision, source.target_language, {}, {}};
  result.pages.reserve(source.pages.size());
  for (auto& page : source.pages)
    result.pages.push_back({page.page_number, std::move(page.text)});

  std::string models;
  for (const auto& [language, indices] : plan.batches) {
    PinnedTranslationSource batch{source.revision, {}, language, source.target_language};
    batch.pages.reserve(indices.size());
    for (const auto index : indices)
      batch.pages.push_back(
          {result.pages[index].source_page_number, std::move(result.pages[index].text)}
      );
    auto translated = prepare_translation(std::move(batch), translate, stop);
    for (std::size_t i = 0; i < indices.size(); ++i)
      result.pages[indices[i]] = std::move(translated.pages[i]);
    if (translated.provenance.model) {
      if (!models.empty()) models += "; ";
      models += *translated.provenance.model;
    }
    result.provenance = std::move(translated.provenance);
  }
  if (plan.batches.size() > 1) {
    result.provenance.source_language.reset();
    if (!models.empty()) result.provenance.model = std::move(models);
  }
  if (!plan.unclassified_pages.empty()) {
    std::string note = plan.unclassified_pages.size() == 1 ? "Review unchanged page "
                                                           : "Review unchanged pages ";
    constexpr std::size_t displayed_pages = 10;
    for (std::size_t i = 0; i < std::min(plan.unclassified_pages.size(), displayed_pages); ++i) {
      if (i != 0) note += ", ";
      note += std::to_string(plan.unclassified_pages[i]);
    }
    if (plan.unclassified_pages.size() > displayed_pages)
      note += " and " + std::to_string(plan.unclassified_pages.size() - displayed_pages) + " more";
    note += ". Language detection was inconclusive.";
    if (result.provenance.instructions) note += "\n" + *result.provenance.instructions;
    result.provenance.instructions = std::move(note);
  }
  return result;
}

} // namespace holder::translation
