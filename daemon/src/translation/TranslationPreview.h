#pragma once

#include "api/Contract.h"

#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace holder::api {
struct PlanningTrace;
}

namespace holder::platform {
class Db;
}

namespace holder::translation {

// The two Portuguese packages have identical inference files. Keep regional
// tags on the document while selecting one shared download.
inline std::string_view model_language(std::string_view source) {
  return source == "pt-BR" || source == "pt-PT" ? "pt" : source;
}

struct EngineResult {
  std::vector<std::string> text;
  holder::contract::TranslationProvenance provenance;
};

struct TranslationSegment {
  int source_page_number;
  std::string_view text;
  // Available when joining physical lines may push a sentence over the engine limit.
  std::string_view original_text{};
};

struct SentenceTooLong : std::runtime_error {
  SentenceTooLong(int page, std::size_t token_limit);
};

// The engine returns one translated string per segment, in input order.
using TranslateSegments = std::function<EngineResult(
    std::span<const TranslationSegment> segments,
    std::string_view source_language,
    std::string_view target_language,
    const std::atomic<bool>& stop
)>;

// Runs one batch on Metal. A retry starts that same batch on CPU from the beginning.
EngineResult translate_with_cpu_fallback(
    const std::function<EngineResult(bool using_gpu)>& translate,
    const std::atomic<bool>& stop,
    const std::function<void()>& suspend_gpu
);

std::optional<std::string> translate_document_title(
    const std::optional<std::string>& title,
    std::string_view target,
    const TranslateSegments& translate,
    const std::atomic<bool>& stop
);

struct PinnedTranslationSource {
  holder::contract::DocumentRevision revision;
  std::vector<holder::contract::ExtractionPage> pages;
  std::optional<std::string> source_language;
  std::string target_language;
  std::optional<std::string> title{};
};

// Page indices grouped by the language they need translating from. Pages outside the
// plan are copied unchanged.
struct PageTranslationPlan {
  std::map<std::string, std::vector<std::size_t>> batches;
  std::vector<int> unclassified_pages;
};

PageTranslationPlan plan_page_translation(
    const PinnedTranslationSource& source,
    const std::atomic<bool>& stop
);

holder::contract::NewTranslation translate_planned_pages(
    PinnedTranslationSource source,
    const PageTranslationPlan& plan,
    const TranslateSegments& translate,
    const std::atomic<bool>& stop
);

PinnedTranslationSource pin_translation_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::optional<std::string>& source_language,
    const std::string& target_language
);

// Runs without a database connection or project lock. The result is ready for review.
holder::contract::NewTranslation prepare_translation(
    PinnedTranslationSource source,
    const TranslateSegments& translate,
    const std::atomic<bool>& stop = std::atomic<bool>{false},
    api::PlanningTrace* trace = nullptr,
    const TranslateSegments* translate_title = nullptr
);

} // namespace holder::translation
