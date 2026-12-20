#include "text/IcuTextSegmenter.h"

#include <unicode/brkiter.h>
#include <unicode/locid.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/utext.h>
#include <unicode/utf8.h>
#include <unicode/uvernum.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::text {
namespace {

using holder::contract::Segmentation;
using holder::contract::Span;

void check(UErrorCode status, const char* what) {
  if (U_FAILURE(status)) throw std::runtime_error(std::string(what) + ": " + u_errorName(status));
}

// The caller's language as an ICU locale; the root locale when there is none or ICU cannot read it.
icu::Locale locale(const std::optional<std::string>& language) {
  if (!language) return icu::Locale::getRoot();
  UErrorCode status = U_ZERO_ERROR;
  auto found = icu::Locale::forLanguageTag(*language, status);
  return U_FAILURE(status) || found.isBogus() ? icu::Locale::getRoot() : found;
}

// [start, end) without the white space around it, or nothing when it is all white space.
std::optional<Span> trimmed(const std::string& bytes, std::int32_t start, std::int32_t end) {
  const auto* s = reinterpret_cast<const std::uint8_t*>(bytes.data());
  while (start < end) {
    std::int32_t next = start;
    UChar32 c = 0;
    U8_NEXT(s, next, end, c);
    if (!u_isUWhiteSpace(c)) break;
    start = next;
  }
  while (end > start) {
    std::int32_t previous = end;
    UChar32 c = 0;
    U8_PREV(s, start, previous, c);
    if (!u_isUWhiteSpace(c)) break;
    end = previous;
  }
  if (end <= start) return std::nullopt;
  return Span{start, end};
}

class IcuTextSegmenter final : public holder::contract::TextSegmenter {
 public:
  Segmentation segment(const std::string& bytes, const std::optional<std::string>& language)
      override {
    UErrorCode status = U_ZERO_ERROR;
    icu::LocalUTextPointer text(
        utext_openUTF8(nullptr, bytes.data(), static_cast<int64_t>(bytes.size()), &status)
    );
    check(status, "ICU text");
    const auto where = locale(language);
    Segmentation result{"icu " U_ICU_VERSION, {}, {}};

    auto words =
        detail::break_iterator(icu::BreakIterator::createWordInstance, where, text.getAlias());
    for (auto start = words->first(), end = words->next(); end != icu::BreakIterator::DONE;
         start = end, end = words->next()) {
      // Every segment that isn't whitespace: words, numbers, punctuation, symbols and emoji.
      if (const auto token = trimmed(bytes, start, end)) result.tokens.push_back(*token);
    }

    auto sentences =
        detail::break_iterator(icu::BreakIterator::createSentenceInstance, where, text.getAlias());
    for (auto start = sentences->first(), end = sentences->next(); end != icu::BreakIterator::DONE;
         start = end, end = sentences->next()) {
      if (const auto sentence = trimmed(bytes, start, end)) result.sentences.push_back(*sentence);
    }
    return result;
  }
};

} // namespace

std::unique_ptr<icu::BreakIterator> detail::break_iterator(
    BreakIteratorFactory create,
    const icu::Locale& where,
    UText* text
) {
  // Create first, then read the status the factory set.
  UErrorCode status = U_ZERO_ERROR;
  std::unique_ptr<icu::BreakIterator> iterator(create(where, status));
  check(status, "ICU break iterator");
  if (!iterator) throw std::runtime_error("ICU break iterator: none created");
  // Over a UTF-8 UText, ICU's offsets are byte offsets into the text.
  iterator->setText(text, status);
  check(status, "ICU break iterator text");
  return iterator;
}

std::shared_ptr<holder::contract::TextSegmenter> make_icu_text_segmenter() {
  return std::make_shared<IcuTextSegmenter>();
}

} // namespace holder::text
