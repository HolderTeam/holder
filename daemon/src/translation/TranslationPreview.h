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

// Run on a worker. Returns the pages for review, ready for Core's create_translation operation.
holder::contract::NewTranslation prepare_translation(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::string& source_language,
    const std::string& target_language,
    const TranslateSegments& translate
);

} // namespace holder::translation
