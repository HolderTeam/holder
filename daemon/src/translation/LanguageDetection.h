#pragma once

#include "api/Contract.h"

#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::translation {

struct SourceLanguageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ConflictingSourceLanguage : SourceLanguageError {
  using SourceLanguageError::SourceLanguageError;
};

enum class InconclusiveWindows { Reject, Skip, SkipWithEnglishPreference };

struct LanguageDetectionEvidence {
  std::vector<int> examined_pages;
  std::size_t inconclusive_windows = 0;
};

bool source_language_detection_enabled();

// Detect a language with local fingerprints. Conclusive windows must agree.
// Throws SourceLanguageError if the evidence is insufficient or fingerprints are unavailable.
std::string detect_source_language(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence
);

} // namespace holder::translation
