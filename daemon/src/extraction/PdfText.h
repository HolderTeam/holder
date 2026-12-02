#pragma once

#include "api/Contract.h"

#include <atomic>
#include <filesystem>
#include <vector>

namespace holder::extraction {

// The worker holds one verified PDF in memory at a time.
inline constexpr long long max_pdf_bytes = 128LL * 1024 * 1024;

holder::contract::ExtractionProvenance pdf_provenance();
std::vector<holder::contract::ExtractionPage> extract_pdf_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop
);

} // namespace holder::extraction
