#pragma once

#include "api/Contract.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace holder::platform {
class Db;
}

namespace holder::translation {

struct EngineResult {
  std::vector<std::string> text;
  holder::contract::TranslationProvenance provenance;
};

// The engine returns one translated string per segment, in input order.
using TranslateSegments = std::function<EngineResult(
    std::span<const std::string_view> segments,
    std::string_view source_language,
    std::string_view target_language
)>;

struct PinnedTranslationSource {
  holder::contract::DocumentRevision revision;
  std::vector<holder::contract::ExtractionPage> pages;
  std::string source_language;
  std::string target_language;
};

PinnedTranslationSource pin_translation_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::string& source_language,
    const std::string& target_language
);

// Runs without a database connection or project lock. The result is ready for review.
holder::contract::NewTranslation prepare_translation(
    PinnedTranslationSource source,
    const TranslateSegments& translate
);

} // namespace holder::translation
