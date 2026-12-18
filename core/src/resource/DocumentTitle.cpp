#include "resource/DocumentTitle.h"

#include <algorithm>
#include <cctype>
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
  auto title = trim(name);
  if (title.size() >= 4) {
    auto extension = title.substr(title.size() - 4);
    std::ranges::transform(extension, extension.begin(), [](unsigned char ch) {
      return static_cast<char>(std::tolower(ch));
    });
    if (extension == ".pdf") title.resize(title.size() - 4);
  }
  std::ranges::replace(title, '_', ' ');
  return trim(title);
}

bool meaningful(const std::string& title) {
  if (title.size() > 400 || std::ranges::any_of(title, [](unsigned char ch) {
        return ch < 32 || ch == 127;
      }))
    return false;
  if (std::ranges::none_of(title, [](unsigned char ch) {
        return ch >= 128 || std::isalpha(ch);
      }))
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
    return static_cast<char>(std::tolower(ch));
  });
  return !folded.ends_with(".pdf") && !folded.starts_with("microsoft word -") &&
         !folded.starts_with("microsoft powerpoint -") && !std::regex_match(title, placeholder) &&
         !std::regex_match(title, identifier);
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
    return Candidate{
        {std::move(method), {}, {observes}, cost},
        [read = std::move(read)]() -> std::optional<Fact> {
          auto title = read();
          if (meaningful(title)) return UsableTitle{.value = std::move(title)};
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

} // namespace holder::resource
