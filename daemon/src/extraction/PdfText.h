#pragma once

#include "api/Contract.h"

#include <atomic>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string_view>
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
  std::string metadata_title{};
  std::string layout_title{};
};

struct PdfTitleEvidence {
  std::string metadata;
  std::string layout;
};

PdfTitleEvidence read_pdf_title_evidence(const std::filesystem::path& file);

struct OcrLanguageUnavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};

enum class PdfTextMode { RecognizeBlankPages, EmbeddedOnly };

holder::contract::ExtractionProvenance pdf_provenance();
std::optional<std::string_view> configured_ocr_language();
std::string_view default_ocr_language();
bool ocr_language_available(std::string_view language);
ExtractedText extract_pdf_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::optional<std::string_view> language = std::nullopt,
    PdfTextMode mode = PdfTextMode::RecognizeBlankPages,
    const ExtractedText* reusable_sample = nullptr,
    bool log_timing = false
);
ExtractedText sample_pdf_ocr(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::span<const int> page_numbers,
    std::string_view language,
    bool log_timing = false
);
ExtractedText extract_image_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::optional<std::string_view> language = std::nullopt
);

} // namespace holder::extraction
