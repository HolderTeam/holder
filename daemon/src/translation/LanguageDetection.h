#pragma once

#include "api/Contract.h"

#include <cstddef>
#include <memory>
#include <optional>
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

struct InconclusiveSourceLanguage : SourceLanguageError {
  using SourceLanguageError::SourceLanguageError;
};

enum class InconclusiveWindows { Reject, Skip, SkipWithEnglishPreference };

struct LanguageDetectionEvidence {
  std::vector<int> examined_pages;
  std::size_t inconclusive_windows = 0;
};

bool source_language_detection_enabled();

// Owns one fingerprint classifier for a scan. Each detect call considers only its own pages.
class SourceLanguageDetector {
 public:
  SourceLanguageDetector();
  std::string detect(
      std::span<const holder::contract::ExtractionPage> pages,
      InconclusiveWindows inconclusive,
      LanguageDetectionEvidence& evidence,
      int minimum_letters = 120
  );

 private:
  std::unique_ptr<void, void (*)(void*)> classifier_;
};

// Detect a language with local fingerprints. Conclusive windows must agree.
// Throws SourceLanguageError if the evidence is insufficient or fingerprints are unavailable.
std::string detect_source_language(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence
);

std::optional<std::string> detect_title_language(const std::string& title);

} // namespace holder::translation
