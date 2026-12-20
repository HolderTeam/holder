#include "translation/LanguageDetection.h"

#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
#include "platform/DetachedProcess.h"

#ifdef _WIN32
#include <textcat.h>
#else
#include <libexttextcat/textcat.h>
#endif

#include <utf8proc.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
#endif

namespace holder::translation {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
namespace {

constexpr std::size_t sample_bytes = 768;
constexpr auto undetermined = "Could not determine the source language. Choose it explicitly.";

bool continuation(char byte) { return (static_cast<unsigned char>(byte) & 0xc0U) == 0x80U; }

std::string_view sample(std::string_view text, std::size_t start) {
  while (start < text.size() && continuation(text[start]))
    ++start;
  auto end = std::min(text.size(), start + sample_bytes);
  while (end < text.size() && continuation(text[end]))
    --end;
  return text.substr(start, end - start);
}

// The UTF-8 bytes of [text]'s letters (categories L*). libexttextcat scores byte sequences, so a
// Chinese letter counts about three times a Latin one, much as the classifier weighs them; digits
// and punctuation count nothing. Measured against other gates on #853.
std::size_t letter_bytes(std::string_view text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t count = 0;
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) {
      ++offset;
      continue;
    }
    const auto category = utf8proc_category(code);
    if (category >= UTF8PROC_CATEGORY_LU && category <= UTF8PROC_CATEGORY_LO)
      count += static_cast<std::size_t>(length);
    offset += static_cast<std::size_t>(length);
  }
  return count;
}

std::optional<std::string> classify(
    void* classifier,
    std::string_view sample_text,
    InconclusiveWindows inconclusive
) {
  // Older libexttextcat builds expect a NUL-terminated input even when given a length.
  const std::string input(sample_text);
  const auto* output = textcat_Classify(classifier, input.c_str(), input.size());
  const std::string_view guess(output ? output : "");
  // The catalog commonly ranks English first with Scots as its only alternate.
  // Preserve those English pages in automatic translation instead of guessing the
  // rest of the document's language for them.
  if (inconclusive == InconclusiveWindows::SkipWithEnglishPreference &&
      guess == "[en--utf8][sco--utf8]")
    return "en";
  if (!guess.starts_with('[') || !guess.ends_with(']') ||
      guess.find('[', 1) != std::string_view::npos)
    return std::nullopt;

  const auto label = guess.substr(1, guess.size() - 2);
  if (label.starts_with("zh-TW-")) return "zh-Hant";
  const auto code = label.substr(0, label.find('-'));
  if (code.size() < 2 || code.size() > 3 ||
      code.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos)
    return std::nullopt;
  return std::string(code);
}

std::filesystem::path fingerprint_directory() {
#ifdef _WIN32
  const auto* configured = _wgetenv(L"HOLDER_LANGUAGE_FINGERPRINTS_DIR");
#else
  const auto* configured = std::getenv("HOLDER_LANGUAGE_FINGERPRINTS_DIR");
#endif
  if (configured && *configured) return configured;

  const auto executable = holder::platform::current_executable_path();
  if (!executable.empty()) {
    const auto bin = executable.parent_path();
#ifdef _WIN32
    const std::array candidates{
        bin / "language-fingerprints",
        bin.parent_path() / "language-fingerprints"
    };
#else
    const std::array candidates{bin.parent_path() / "share/holder-daemon/language-fingerprints"};
#endif
    for (const auto& bundled : candidates) {
      std::error_code error;
      if (std::filesystem::is_regular_file(bundled / "fpdb.conf", error)) return bundled;
    }
  }
  return HOLDER_LANGUAGE_FINGERPRINTS_DIR;
}

} // namespace
#endif

bool source_language_detection_enabled() {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
  return true;
#else
  return false;
#endif
}

std::string detect_source_language(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence
) {
  return SourceLanguageDetector{}.detect(pages, inconclusive, evidence);
}

SourceLanguageDetector::SourceLanguageDetector()
    : classifier_(nullptr, [](void* classifier) {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
        textcat_Done(classifier);
#else
        (void)classifier;
#endif
      }) {
}

std::string SourceLanguageDetector::detect(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence,
    std::size_t minimum_letter_bytes
) {
  evidence = {};
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
  struct Sample {
    int page;
    std::array<std::string_view, 3> windows;
  };
  std::vector<Sample> samples;
  for (const auto& page : pages) {
    std::array<std::string_view, 3> windows{sample(page.text, 0), {}, {}};
    if (page.text.size() > sample_bytes) {
      if (page.text.size() >= 2 * sample_bytes)
        windows[1] = sample(page.text, (page.text.size() - sample_bytes) / 2);
      windows[2] = sample(page.text, page.text.size() - sample_bytes);
    }
    for (auto& window : windows)
      if (letter_bytes(window) < minimum_letter_bytes) window = {};
    if (std::ranges::any_of(windows, [](auto window) {
          return !window.empty();
        }))
      samples.push_back({page.page_number, windows});
  }
  if (samples.empty()) throw InconclusiveSourceLanguage(undetermined);

  if (!classifier_) {
    const auto directory = fingerprint_directory();
    if (!directory.empty()) {
      const auto config = (directory / "fpdb.conf").u8string();
      const auto prefix = (directory / "").u8string();
      classifier_.reset(special_textcat_Init(
          reinterpret_cast<const char*>(config.c_str()),
          reinterpret_cast<const char*>(prefix.c_str())
      ));
    }
    if (!classifier_)
      throw SourceLanguageError("Language detection data is unavailable. Choose a source language."
      );
  }

  // Check all windows on up to three representative pages.
  std::string language;
  const std::array<std::size_t, 3> positions{0, samples.size() / 2, samples.size() - 1};
  std::size_t previous = samples.size();
  for (const auto position : positions) {
    if (position == previous) continue;
    evidence.examined_pages.push_back(samples[position].page);
    for (const auto window : samples[position].windows) {
      if (window.empty()) continue;
      auto guess = classify(classifier_.get(), window, inconclusive);
      if (!guess) {
        ++evidence.inconclusive_windows;
        if (inconclusive == InconclusiveWindows::Reject)
          throw InconclusiveSourceLanguage(undetermined);
        continue;
      }
      if (language.empty())
        language = std::move(*guess);
      else if (*guess != language)
        throw ConflictingSourceLanguage(
            "Could not determine the source language because samples disagree. Choose it explicitly."
        );
    }
    previous = position;
  }
  if (language.empty()) throw InconclusiveSourceLanguage(undetermined);
  return language;
#else
  (void)pages;
  (void)inconclusive;
  (void)minimum_letter_bytes;
  throw SourceLanguageError(
      "Language detection is unavailable on this daemon. Choose a source language."
  );
#endif
}

std::optional<std::string> detect_title_language(const std::string& title) {
  const holder::contract::ExtractionPage sample{1, title};
  LanguageDetectionEvidence evidence;
  try {
    return SourceLanguageDetector{}
        .detect({&sample, 1}, InconclusiveWindows::SkipWithEnglishPreference, evidence, 24);
  } catch (const SourceLanguageError&) {
    return std::nullopt;
  }
}

} // namespace holder::translation
