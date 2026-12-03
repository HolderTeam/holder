#include "translation/TranslationPreview.h"

#include "api/CoreErrors.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "project/ProjectRepo.h"
#include "resource/ExtractionStore.h"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace holder::translation {
namespace {

bool blank(std::string_view text) {
  return text.find_first_not_of(" \t\r\n\f\v") == std::string_view::npos;
}

std::pair<holder::contract::DocumentRevision, holder::contract::Extraction> pin_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id
) {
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
    const auto head = git.head_oid();
    if (!head) throw holder::contract::NotFound("No saved extraction revision");
    holder::contract::DocumentRevision reference{extraction_id, *head};
    auto extraction = holder::resource::read_extraction_revision(git, *current, reference);
    return std::pair{std::move(reference), std::move(extraction)};
  });
}

} // namespace

holder::contract::NewTranslation prepare_translation(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::string& source_language,
    const std::string& target_language,
    const TranslateSegments& translate
) {
  if (blank(source_language) || blank(target_language))
    throw holder::contract::InvalidArgument("Source and target languages are required");
  auto [reference, extraction] = pin_source(db, project_id, extraction_id);
  std::vector<std::string_view> segments;
  for (const auto& page : extraction.pages) {
    if (!blank(page.text)) segments.emplace_back(page.text);
  }
  if (segments.empty())
    throw holder::contract::InvalidArgument("Saved extraction contains no text to translate");

  auto result = translate(segments, source_language, target_language);
  if (result.text.size() != segments.size() || std::ranges::any_of(result.text, blank))
    throw std::runtime_error("Translation engine returned incomplete segments");
  if (blank(result.provenance.processor) || blank(result.provenance.processor_version))
    throw std::runtime_error("Translation engine returned incomplete provenance");

  result.provenance.source_language = source_language;
  holder::contract::NewTranslation preview{
      std::move(reference),
      target_language,
      {},
      std::move(result.provenance)
  };
  preview.pages.reserve(extraction.pages.size());
  std::size_t segment = 0;
  for (auto& page : extraction.pages) {
    auto text = blank(page.text) ? std::move(page.text) : std::move(result.text[segment++]);
    preview.pages.push_back({page.page_number, std::move(text)});
  }
  return preview;
}

} // namespace holder::translation
