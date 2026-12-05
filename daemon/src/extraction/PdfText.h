#pragma once

#include "api/Contract.h"

#include <atomic>
#include <filesystem>
#include <vector>

namespace holder::extraction {

// The worker holds one verified asset in memory at a time.
inline constexpr long long max_extraction_bytes = 128LL * 1024 * 1024;
inline constexpr auto pdf_extraction_operation = "pdf_embedded_text";

struct ExtractedText {
  std::vector<holder::contract::ExtractionPage> pages;
  holder::contract::ExtractionProvenance provenance;
  std::optional<holder::contract::OcrProvenance> ocr;
  std::vector<int> deferred_ocr_pages;
};

holder::contract::ExtractionProvenance pdf_provenance();
ExtractedText extract_pdf_text(const std::filesystem::path& file, const std::atomic<bool>& stop);
ExtractedText extract_image_text(const std::filesystem::path& file, const std::atomic<bool>& stop);

} // namespace holder::extraction
