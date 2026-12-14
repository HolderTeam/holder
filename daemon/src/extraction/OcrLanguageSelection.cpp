#include "extraction/OcrLanguageSelection.h"

#include "translation/LanguageAction.h"
#include "translation/LanguageDetection.h"

#include <algorithm>

namespace holder::extraction {
namespace {

std::string_view tesseract_language(std::string_view tag) {
  // Match recognition configurations Holder ships or manages. Returning an
  // empty value leaves the choice open for an explicit installed configuration.
  if (tag == "en") return "eng";
  if (tag == "fr") return "fra";
  if (tag == "de") return "deu";
  return {};
}

std::string evidence_summary(const ExtractedText& sample) {
  if (sample.pages.empty()) return "No text was obtained for language detection.";
  std::string pages;
  std::size_t count = 0;
  for (const auto& page : sample.pages) {
    if (page.text.empty()) continue;
    if (++count <= 3) {
      if (!pages.empty()) pages += ", ";
      pages += std::to_string(page.page_number);
    }
  }
  if (pages.empty()) return "No text was obtained for language detection.";
  const auto engine = sample.ocr
                          ? "Tesseract " + sample.ocr->processor_version + " (" +
                                sample.ocr->language + ")"
                          : sample.provenance.processor + " " + sample.provenance.processor_version;
  if (count > 3) return engine + " supplied text from " + std::to_string(count) + " pages.";
  return engine + " supplied text from pages " + pages + ".";
}

} // namespace

ExtractedText extract_with_automatic_ocr(
    const std::filesystem::path& file,
    bool pdf,
    const std::atomic<bool>& stop,
    api::PlanningTrace& trace
) {
  using namespace contract;
  ExtractedText embedded;
  if (pdf) {
    embedded = extract_pdf_text(file, stop, std::nullopt, PdfTextMode::EmbeddedOnly);
    if (embedded.deferred_ocr_pages.empty()) {
      trace = {stop.load() ? "cancelled" : "not_needed", {}};
      return embedded;
    }
  }

  if (!translation::source_language_detection_enabled()) {
    trace = {"unavailable", {}};
    throw OcrLanguageUnavailable(
        "Automatic OCR language detection is unavailable. Choose a language explicitly."
    );
  }

  std::vector<planning::AvailableAction> actions;
  std::vector<ExtractionPage> sample;
  auto add_sample = [&](std::string id, int cost, std::function<ExtractedText()> read) {
    actions.push_back(
        {{"sample-language:" + id, {}, {{Fact{LanguageSample{.value = id}}, std::nullopt}}, cost},
         [&, id, read = std::move(read)](const State&) {
           auto result = read();
           auto detail = evidence_summary(result);
           sample = std::move(result.pages);
           if (std::ranges::none_of(sample, [](const auto& page) {
                 return !page.text.empty();
               }))
             return planning::Observation{{}, std::move(detail)};
           return planning::Observation{{LanguageSample{.value = id}}, std::move(detail)};
         }}
    );
    actions.push_back(translation::detect_language_action(std::move(id), [&] {
      return std::span{sample};
    }));
  };

  if (pdf) {
    add_sample("embedded-pdf-text", 1, [&] {
      return std::move(embedded);
    });
    add_sample("first-page", 2, [&] {
      return sample_pdf_ocr(file, stop, false);
    });
    add_sample("interior-pages", 3, [&] {
      return sample_pdf_ocr(file, stop, true);
    });
  } else {
    add_sample("image", 2, [&] {
      return extract_image_text(file, stop);
    });
  }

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
  if (selected.empty()) {
    std::string message = "Could not select an OCR language. Choose it explicitly.";
    for (const auto& step : trace.steps)
      message += " " + step.detail;
    throw OcrLanguageUnavailable(message);
  }
  return pdf ? extract_pdf_text(file, stop, selected) : extract_image_text(file, stop, selected);
}

} // namespace holder::extraction
