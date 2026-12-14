#pragma once

#include "api/generated/DaemonTypes.h"
#include "extraction/PdfText.h"

namespace holder::extraction {

ExtractedText extract_with_automatic_ocr(
    const std::filesystem::path& file,
    bool pdf,
    const std::atomic<bool>& stop,
    api::PlanningTrace& trace
);

} // namespace holder::extraction
