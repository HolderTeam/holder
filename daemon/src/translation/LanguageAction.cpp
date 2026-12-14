#include "translation/LanguageAction.h"

#include "translation/LanguageDetection.h"

namespace holder::translation {

planning::AvailableAction detect_language_action(
    std::string sample_id,
    std::function<std::span<const contract::ExtractionPage>()> pages
) {
  using namespace contract;
  Action action{
      "detect-language:" + sample_id,
      {{Fact{LanguageSample{.value = sample_id}}, std::nullopt}},
      {{std::nullopt, Observe{ObserveFactKind::DocumentSourceLanguage}}},
      1
  };
  return {
      std::move(action),
      [sample_id = std::move(sample_id), pages = std::move(pages)](const State&) {
        std::vector<int> classified_pages;
        auto evidence = [&] {
          if (classified_pages.empty()) return std::string{};
          std::string numbers;
          for (const int page : classified_pages) {
            if (!numbers.empty()) numbers += ", ";
            numbers += std::to_string(page);
          }
          return " libexttextcat examined pages " + numbers + " of " + sample_id + ".";
        };
        try {
          auto value = detect_source_language(pages(), &classified_pages);
          return planning::Observation{
              {SourceLanguage{.value = value}},
              "libexttextcat identified " + value + "." + evidence()
          };
        } catch (const ConflictingSourceLanguage& error) {
          return planning::Observation{{}, error.what() + evidence(), true};
        } catch (const SourceLanguageError& error) {
          return planning::Observation{{}, error.what() + evidence()};
        }
      }
  };
}

std::string resolve_source_language(
    std::span<const contract::ExtractionPage> pages,
    const std::atomic<bool>& stop,
    api::PlanningTrace* trace
) {
  using namespace contract;
  const std::string sample_id = "saved-extraction";
  const auto result = planning::execute(
      {{LanguageSample{.value = sample_id}}},
      {{{std::nullopt, Known{KnownFactKind::DocumentSourceLanguage}}}},
      {detect_language_action(
          sample_id,
          [pages] {
            return pages;
          }
      )},
      stop
  );
  if (trace) *trace = result.trace;
  if (const auto* language = planning::find<SourceLanguage>(result.state)) return language->value;
  if (!result.trace.steps.empty()) throw SourceLanguageError(result.trace.steps.back().detail);
  throw SourceLanguageError("Source language resolution was cancelled.");
}

} // namespace holder::translation
