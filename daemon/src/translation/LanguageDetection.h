#pragma once

#include "api/Contract.h"

#include <span>
#include <stdexcept>
#include <string>

namespace holder::translation {

struct SourceLanguageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ConflictingSourceLanguage : SourceLanguageError {
  using SourceLanguageError::SourceLanguageError;
};

bool source_language_detection_enabled();

// Suggest a language for saved text, using local fingerprints independently of installed
// translation models. Throws SourceLanguageError if evidence or fingerprints are unavailable.
std::string detect_source_language(
    std::span<const holder::contract::ExtractionPage> pages,
    std::vector<int>* classified_pages = nullptr
);

} // namespace holder::translation
