#pragma once

#include "api/Contract.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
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

// A window libexttextcat can't classify is skipped; windows that disagree are still refused.
// SkipMinority also refuses when fewer than half of the pages examined have a conclusive window,
// so one readable page doesn't decide for a document libexttextcat can't otherwise read.
enum class InconclusiveWindows { Skip, SkipMinority, SkipWithEnglishPreference };

struct LanguageDetectionEvidence {
  std::vector<int> examined_pages;
  std::size_t inconclusive_windows = 0;
};

bool source_language_detection_enabled();

// What Han without enough kana to be Japanese is taken for. Chinese for a page, as Japanese prose
// is rarely so short of kana; undecided for a title, which may be a Japanese name in kanji alone,
// such as 東京都立中央図書館.
enum class HanAlone { Chinese, Undecided };

// Owns one fingerprint classifier for a scan. Each detect call considers only its own pages.
class SourceLanguageDetector {
 public:
  SourceLanguageDetector();
  std::string detect(
      std::span<const holder::contract::ExtractionPage> pages,
      InconclusiveWindows inconclusive,
      LanguageDetectionEvidence& evidence,
      // A window needs this many bytes of letters to be classified: about 120 Latin letters, or
      // 40 to 60 in other scripts.
      std::size_t minimum_letter_bytes = 120,
      HanAlone han_alone = HanAlone::Chinese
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

// The language libexttextcat's [answer], such as "[en--utf8]", names, or none when it is unknown
// or names several.
std::optional<std::string> language_from_answer(
    std::string_view answer,
    InconclusiveWindows inconclusive
);

// What script_language gives for Chinese with no more Traditional than Simplified characters.
inline constexpr std::string_view either_chinese = "zh-*";

// The language [text]'s letters show by script alone, when most are Chinese, Japanese or Korean:
// Korean when most are Hangul; Japanese when a quarter of the rest are kana; otherwise Chinese
// once there are 20 Han characters, as short Han may be Japanese, unless [han_alone] is Undecided:
// "zh-Hant" when more of them are Traditional than Simplified, "zh" when fewer, and
// either_chinese when neither.
std::optional<std::string> script_language(
    std::string_view text,
    HanAlone han_alone = HanAlone::Chinese
);

// A title needs 24 bytes of letters: about 24 Latin letters, or 8 to 10 Chinese or Japanese.
std::optional<std::string> detect_title_language(const std::string& title);

} // namespace holder::translation
