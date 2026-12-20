#include "api/Contract.h"

#include "text/Segment.h"
#include "text/Tokenize.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::contract {

Tokenization tokenize(const TokenizeRequest& request) {
  // index is the only scheme, and it doesn't depend on language.
  const auto& input = request.text;
  if (input.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to tokenize.");
  Tokenization result{TokenizationScheme::Index, std::nullopt, {}};
  for (auto& token : holder::text::index_tokens(input)) {
    result.tokens.push_back(
        {static_cast<std::int32_t>(token.start),
         static_cast<std::int32_t>(token.end),
         input.substr(token.start, token.end - token.start),
         std::move(token.normalized)}
    );
  }
  return result;
}

namespace {

std::mutex& segmenter_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::shared_ptr<TextSegmenter>& registered_segmenter() {
  static std::shared_ptr<TextSegmenter> segmenter;
  return segmenter;
}

std::shared_ptr<TextSegmenter> current_segmenter() {
  std::lock_guard lock(segmenter_mutex());
  return registered_segmenter();
}

Span span(const holder::text::TextSpan& value) {
  return {static_cast<std::int32_t>(value.start), static_cast<std::int32_t>(value.end)};
}

// A host's spans must lie in the text, in order, without overlapping, at character boundaries.
void check_spans(const std::vector<Span>& spans, std::string_view text, const char* kind) {
  const auto boundary = [&](std::int32_t offset) {
    const auto at = static_cast<std::size_t>(offset);
    return at == text.size() || (static_cast<unsigned char>(text[at]) & 0xC0) != 0x80;
  };
  std::int32_t previous = 0;
  for (const auto& span : spans) {
    if (span.start < previous || span.end <= span.start ||
        static_cast<std::size_t>(span.end) > text.size() || !boundary(span.start) ||
        !boundary(span.end))
      throw std::runtime_error(
          std::string("TextSegmenter returned ") + kind + " " + std::to_string(span.start) + "-" +
          std::to_string(span.end) + ", outside the text, out of order or within a character"
      );
    previous = span.end;
  }
}

} // namespace

Segmentation segment(const SegmentRequest& request) {
  const auto& text = request.text;
  if (text.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to segment.");
  if (!holder::text::valid_text(text))
    throw InvalidArgument("Text must be valid UTF-8 without NUL characters.");
  if (const auto segmenter = current_segmenter()) {
    auto result = segmenter->segment(text, request.language);
    // A name C and Kotlin callers can read whole: not empty, valid UTF-8, without NUL.
    if (result.segmenter.empty() || !holder::text::valid_text(result.segmenter))
      throw std::runtime_error("TextSegmenter returned an empty or malformed segmenter name");
    check_spans(result.words, text, "word");
    check_spans(result.sentences, text, "sentence");
    return result;
  }
  const auto found = holder::text::fallback_segments(text);
  Segmentation result{std::string(holder::text::kFallbackSegmenter), {}, {}};
  for (const auto& word : found.words)
    result.words.push_back(span(word));
  for (const auto& sentence : found.sentences)
    result.sentences.push_back(span(sentence));
  return result;
}

void register_text_segmenter(std::shared_ptr<TextSegmenter> provider) {
  std::shared_ptr<TextSegmenter> previous;
  {
    std::lock_guard lock(segmenter_mutex());
    previous.swap(registered_segmenter());
    registered_segmenter() = std::move(provider);
  }
  // Released after unlocking: a host's destructor may register another segmenter.
}

} // namespace holder::contract
