#include "extraction/OcrLanguageSelection.h"

#include "translation/LanguageAction.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

namespace holder::extraction {
namespace {

// These are the recognition configurations Holder ships or manages.
constexpr std::array<std::pair<std::string_view, std::string_view>, 3> ocr_languages{
    {{"en", "eng"}, {"fr", "fra"}, {"de", "deu"}}
};

std::string_view tesseract_language(std::string_view tag) {
  for (const auto& [language, model] : ocr_languages)
    if (tag == language) return model;
  return {};
}

std::string_view sampling_language(std::string_view preferred) {
  if (ocr_language_available(preferred)) return preferred;
  for (const auto& [language, model] : ocr_languages) {
    if (model != preferred && ocr_language_available(model)) return model;
  }
  return {};
}

std::vector<int> representative_pages(std::span<const int> eligible) {
  if (eligible.empty()) return {};
  if (eligible.size() < 3) return {eligible.begin(), eligible.end()};
  return {eligible.front(), eligible[eligible.size() / 2], eligible.back()};
}

std::string evidence_summary(
    const ExtractedText& sample,
    std::string_view recognizer,
    std::span<const int> attempted_pages
) {
  std::string pages;
  for (const auto page : attempted_pages) {
    if (!pages.empty()) pages += ", ";
    pages += std::to_string(page);
  }
  const auto engine = sample.ocr ? "Tesseract " + sample.ocr->processor_version + " (" +
                                       sample.ocr->language + ")"
                                 : "Tesseract (" + std::string(recognizer) + ")";
  if (sample.pages.empty())
    return engine + " sampled pages " + pages + " but obtained no text for language detection.";
  return engine + " sampled pages " + pages + " and supplied text for language detection.";
}

} // namespace

ExtractedText extract_with_automatic_ocr(
    const std::filesystem::path& file,
    bool pdf,
    const std::atomic<bool>& stop,
    api::PlanningTrace& trace,
    AutomaticOcrFallback fallback
) {
  using namespace contract;
  const bool log_timing = fallback == AutomaticOcrFallback::UseDefault &&
                          std::getenv("HOLDER_TEST_OCR_TIMINGS");
  std::vector<int> pages{1};
  if (pdf) {
    auto embedded = extract_pdf_text(file, stop, std::nullopt, PdfTextMode::EmbeddedOnly);
    if (log_timing) spdlog::info("Automatic OCR: finished reading embedded PDF text");
    if (embedded.deferred_ocr_pages.empty()) {
      trace = {stop.load() ? "cancelled" : "not_needed", {}};
      return embedded;
    }
    // Embedded-only extraction identifies the pages the final OCR pass will recognize.
    pages = representative_pages(embedded.deferred_ocr_pages);
  }

  if (!translation::source_language_detection_enabled()) {
    trace = {"unavailable", {}};
    throw OcrLanguageUnavailable(
        "Automatic OCR language detection is unavailable. Choose a language explicitly."
    );
  }

  std::vector<planning::AvailableAction> actions;
  ExtractedText sample;
  std::string_view sampled_with;
  const std::string sample_id = pdf ? "pdf-ocr-pages" : "image";
  actions.push_back(
      {{"sample-language:" + sample_id,
        {},
        {{Fact{LanguageSample{.value = sample_id}}, std::nullopt}},
        2},
       [&](const State&) {
         const auto preferred = default_ocr_language();
         const auto recognizer = sampling_language(preferred);
         if (recognizer.empty())
           return planning::Observation{
               {},
               "Could not load the configured OCR recognizer (" + std::string(preferred) +
                   ") or any supported fallback.",
               true
           };
         if (log_timing) spdlog::info("Automatic OCR: sampling with {}", recognizer);
         auto result = pdf ? sample_pdf_ocr(file, stop, pages, recognizer, log_timing)
                           : extract_image_text(file, stop, recognizer);
         if (log_timing) spdlog::info("Automatic OCR: finished sampling with {}", recognizer);
         std::erase_if(result.pages, [](const auto& page) {
           return page.text.empty();
         });
         auto detail = evidence_summary(result, recognizer, pages);
         if (recognizer != preferred)
           detail = "Configured OCR recognizer (" + std::string(preferred) + ") is unavailable. " +
                    detail;
         sample = std::move(result);
         sampled_with = recognizer;
         if (sample.pages.empty()) return planning::Observation{{}, std::move(detail)};
         return planning::Observation{{LanguageSample{.value = sample_id}}, std::move(detail)};
       }}
  );
  actions.push_back(translation::detect_language_action(
      sample_id,
      [&] {
        return std::span{sample.pages};
      },
      translation::InconclusiveWindows::Skip
  ));

  std::string selected;
  actions.push_back(
      {{"select-ocr-configuration",
        {{std::nullopt, Known{KnownFactKind::DocumentSourceLanguage}}},
        {{std::nullopt, Observe{ObserveFactKind::OcrConfiguration}}},
        1},
       [&](const State& state) {
         const auto& tag = planning::find<SourceLanguage>(state)->value;
         const auto model = tesseract_language(tag);
         if (model.empty() || !ocr_language_available(model))
           return planning::Observation{{}, "No installed OCR configuration for " + tag + "."};
         selected = model;
         return planning::Observation{
             {OcrConfiguration{.value = "tesseract:" + selected}},
             "Selected Tesseract " + selected + " for " + tag + "."
         };
       }}
  );
  auto result = planning::execute(
      {},
      {{{std::nullopt, Known{KnownFactKind::OcrConfiguration}}}},
      std::move(actions),
      stop
  );
  trace = std::move(result.trace);
  if (stop.load()) return {};
  if (selected.empty() && fallback == AutomaticOcrFallback::AskForLanguage) {
    std::string message = "Could not select an OCR language. Choose it explicitly.";
    for (const auto& step : trace.steps)
      message += " " + step.detail;
    throw OcrLanguageUnavailable(message);
  }
  const auto language = selected.empty() ? std::nullopt : std::optional<std::string_view>(selected);
  if (log_timing)
    spdlog::info(
        "Automatic OCR: language planning finished, recognizing with {}",
        language.value_or(default_ocr_language())
    );
  if (!pdf) return extract_image_text(file, stop, language);
  const auto* reusable = sampled_with == language.value_or(default_ocr_language()) ? &sample
                                                                                   : nullptr;
  return extract_pdf_text(
      file,
      stop,
      language,
      PdfTextMode::RecognizeBlankPages,
      reusable,
      log_timing
  );
}

} // namespace holder::extraction
