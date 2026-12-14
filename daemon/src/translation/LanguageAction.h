#pragma once

#include "planning/Execution.h"
#include "translation/LanguageDetection.h"

#include <span>

namespace holder::translation {

// Bind the same detector Action to the text supplied by different platforms or Goals.
planning::AvailableAction detect_language_action(
    std::string sample_id,
    std::function<std::span<const contract::ExtractionPage>()> pages,
    InconclusiveWindows inconclusive
);

std::string resolve_source_language(
    std::span<const contract::ExtractionPage> pages,
    const std::atomic<bool>& stop,
    api::PlanningTrace* trace = nullptr
);

} // namespace holder::translation
