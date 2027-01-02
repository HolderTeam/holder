#include "resource/DocumentTitle.h"
#include "platform/PathText.h"
#include "project/ProjectRepo.h"
#include "resource/ResourceStore.h"
#include "text/Ascii.h"
#include "text/Segment.h"

#include <algorithm>
#include <array>
#include <regex>

namespace holder::resource {
namespace {

std::string trim(std::string_view text) {
  constexpr std::string_view blank = " \t\r\n\v\f";
  const auto start = text.find_first_not_of(blank);
  if (start == std::string_view::npos) return {};
  return std::string(text.substr(start, text.find_last_not_of(blank) - start + 1));
}

std::string filename_title(std::string_view name) {
  static const std::regex legacy_import_id(
      R"(^[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}[-_ ])",
      std::regex::icase
  );
  static const std::regex generated_name(
      R"((doc[ -][0-9]{8}[ -]wa[0-9]+|(document|untitled|scan|file|download)[ .-]*\([0-9]+\)|(camscanner|screenshot|screen[ -]shot)[ .-]*[0-9][0-9 .:()-]*(am|pm)?(…)?|([0-9]{4} +q[1-4] +)?(report|document) +(final +)?v[0-9]+))",
      std::regex::icase
  );
  auto title = trim(name);
  std::smatch prefix;
  if (std::regex_search(title, prefix, legacy_import_id))
    title.erase(0, static_cast<std::size_t>(prefix.length()));
  if (title.size() >= 4) {
    auto extension = title.substr(title.size() - 4);
    std::ranges::transform(extension, extension.begin(), [](unsigned char ch) {
      return static_cast<char>(holder::text::ascii::to_lower(ch));
    });
    if (extension == ".pdf") title.resize(title.size() - 4);
  }
  std::ranges::replace(title, '_', ' ');
  title = trim(title);
  if (title.size() > 400 || std::regex_match(title, generated_name)) return {};
  return title;
}

// Whether [title] can name a document. One chosen automatically needs a letter in some script, so
// symbols, emoji and digits alone aren't used; a user's own title, such as "２０２３", keeps the
// looser check it has always had.
bool meaningful(const std::string& title, bool from_user) {
  if (title.size() > 400 || std::ranges::any_of(title, [](unsigned char ch) {
        return ch < 32 || ch == 127;
      }))
    return false;
  if (from_user ? std::ranges::none_of(
                      title,
                      [](unsigned char ch) {
                        return ch >= 128 || holder::text::ascii::is_letter(ch);
                      }
                  )
                : holder::text::letter_count(title) == 0)
    return false;
  static const std::regex placeholder(
      R"((untitled|document|doc|pdf|scan(ned)?( document)?|image|img|file|download|adobe scan|unknown|microsoft word|microsoft powerpoint)[ ._-]*[0-9 ._-]*)",
      std::regex::icase
  );
  static const std::regex identifier(
      R"([a-f0-9]{16,}|[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12})",
      std::regex::icase
  );
  auto folded = title;
  std::ranges::transform(folded, folded.begin(), [](unsigned char ch) {
    return static_cast<char>(holder::text::ascii::to_lower(ch));
  });
  return !folded.ends_with(".pdf") && !folded.starts_with("microsoft word -") &&
         !folded.starts_with("microsoft powerpoint -") && !std::regex_match(title, placeholder) &&
         !std::regex_match(title, identifier);
}

int priority(std::string_view method) {
  constexpr std::array<std::string_view, 5>
      methods{"user", "pdf_metadata", "filename", "page_layout", "model"};
  return static_cast<int>(std::ranges::find(methods, method) - methods.begin());
}

auto pdf_asset(
    const holder::model::ResourceBundle& owner,
    const contract::ExtractionSource& source
) {
  return std::ranges::find_if(owner.assets, [&](const auto& asset) {
    return asset.asset_id == source.asset_id && asset.plaintext_sha256 == source.plaintext_sha256 &&
           asset.media_type == "application/pdf";
  });
}

std::string evidence_key(const contract::ExtractionSource& source) {
  return "pdf.title." + source.asset_id;
}

std::string checked_key(const contract::ExtractionSource& source) {
  return "pdf.title_metadata_checked." + source.asset_id;
}

std::optional<contract::DocumentTitle> saved_evidence(
    const holder::model::ResourceBundle& owner,
    const contract::ExtractionSource& source
) {
  const auto entry = owner.resource.metadata.find(evidence_key(source));
  if (entry == owner.resource.metadata.end() || entry->second.size() != 3 ||
      entry->second[0] != source.plaintext_sha256 || entry->second[1].empty())
    return std::nullopt;
  return contract::DocumentTitle{entry->second[1], entry->second[2]};
}

} // namespace

std::optional<contract::DocumentTitle> resolve_document_title(
    const DocumentTitleEvidence& evidence,
    const std::atomic<bool>& stop,
    const std::function<std::optional<std::string>()>& generate,
    const std::function<bool()>& model_available
) {
  using namespace contract;
  const Effect observes{std::nullopt, Observe{ObserveFactKind::TitleUsable}};
  const Effect observes_model{std::nullopt, Observe{ObserveFactKind::ModelReady}};
  using ObserveAction = std::function<std::optional<Fact>()>;
  struct Candidate {
    Action action;
    ObserveAction observe;
  };
  const auto title_candidate = [&](std::string method, int cost, auto read) {
    const bool from_user = method == "user";
    return Candidate{
        {std::move(method), {}, {observes}, cost},
        [read = std::move(read), from_user]() -> std::optional<Fact> {
          auto title = read();
          if (meaningful(title, from_user)) return UsableTitle{.value = std::move(title)};
          return std::nullopt;
        }
    };
  };
  std::vector<Candidate> candidates{
      title_candidate(
          "user",
          1,
          [&] {
            return trim(evidence.user_title);
          }
      ),
      title_candidate(
          "pdf_metadata",
          2,
          [&] {
            return trim(evidence.metadata);
          }
      ),
      title_candidate(
          "filename",
          3,
          [&] {
            return filename_title(evidence.filename);
          }
      ),
      title_candidate(
          "page_layout",
          4,
          [&] {
            return trim(evidence.page_layout);
          }
      ),
  };
  if (generate) {
    candidates.push_back(
        {{"resolve_document_title_model",
          {{SourceTextAvailable{.value = true}, std::nullopt}},
          {observes_model},
          1},
         [&]() -> std::optional<Fact> {
           if (!model_available || model_available()) return ReadyModel{.value = "document_title"};
           return std::nullopt;
         }}
    );
    auto model = title_candidate("model", 10, [&] {
      return trim(generate().value_or(""));
    });
    model.action.preconditions.push_back({std::nullopt, Known{KnownFactKind::ModelReady}});
    candidates.push_back(std::move(model));
  }
  PlanningRequest request{
      {{SourceTextAvailable{.value = static_cast<bool>(generate)}}},
      {{{std::nullopt, Known{KnownFactKind::TitleUsable}}}},
      {},
      16
  };
  while (!stop.load()) {
    request.actions.clear();
    for (const auto& candidate : candidates)
      request.actions.push_back(candidate.action);
    const auto plan = plan_actions(request);
    if (plan.status != PlanStatus::Found || plan.action_ids.empty()) break;
    const auto selected = std::ranges::find_if(candidates, [&](const auto& candidate) {
      return candidate.action.action_id == plan.action_ids.front();
    });
    if (auto fact = selected->observe(); fact && !stop.load()) {
      if (auto* title = std::get_if<UsableTitle>(&*fact))
        return DocumentTitle{std::move(title->value), selected->action.action_id};
      request.state.facts.push_back(std::move(*fact));
    }
    candidates.erase(selected);
  }
  return std::nullopt;
}

std::optional<contract::DocumentTitle> effective_document_title(
    const holder::model::ResourceBundle& owner,
    const contract::Extraction& extraction
) {
  const auto asset = pdf_asset(owner, extraction.source);
  if (asset == owner.assets.end()) return extraction.title;
  if (owner.assets.size() == 1 && owner.resource.label != asset->original_filename &&
      !trim(owner.resource.label).empty())
    return contract::DocumentTitle{trim(owner.resource.label), "user"};
  const auto evidence = saved_evidence(owner, extraction.source);
  if (evidence &&
      (!extraction.title || priority(evidence->method) < priority(extraction.title->method)))
    return evidence;
  return extraction.title;
}

bool pdf_metadata_checked(
    const holder::model::ResourceBundle& owner,
    const contract::ExtractionSource& source
) {
  const auto entry = owner.resource.metadata.find(checked_key(source));
  return entry != owner.resource.metadata.end() && entry->second.size() == 1 &&
         entry->second.front() == source.plaintext_sha256;
}

bool save_document_title_evidence(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const contract::ExtractionSource& source,
    const std::optional<contract::DocumentTitle>& title,
    bool metadata_checked
) {
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project) return false;
  const auto guard = git.lock_operation(path_from_utf8(project->root_path));
  const auto current = holder::project::ProjectRepo(db).get(project_id);
  if (!current || current->root_path != project->root_path) return false;
  ResourceStore store(db, nullptr, &git);
  auto owner = store.get(source.resource_id);
  if (!owner || owner->resource.project_id != project_id) return false;
  const auto asset = pdf_asset(*owner, source);
  if (asset == owner->assets.end()) return false;
  bool changed = false;
  if (metadata_checked && !pdf_metadata_checked(*owner, source)) {
    owner->resource.metadata[checked_key(source)] = {source.plaintext_sha256};
    changed = true;
  }
  const auto existing = saved_evidence(*owner, source);
  const bool renamed = owner->assets.size() == 1 &&
                       owner->resource.label != asset->original_filename;
  if (!renamed && title && (!existing || priority(title->method) < priority(existing->method))) {
    owner->resource
        .metadata[evidence_key(source)] = {source.plaintext_sha256, title->text, title->method};
    changed = true;
  }
  if (changed) store.restore_metadata(owner->resource, "Update PDF title evidence");
  return changed;
}

} // namespace holder::resource
