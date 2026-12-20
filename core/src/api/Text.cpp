#include "api/Contract.h"

#include "text/Segment.h"
#include "text/Stem.h"
#include "text/Tokenize.h"
#include "text/Unicode.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::contract {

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

std::string piece(const std::string& text, const Span& span) {
  return text.substr(
      static_cast<std::size_t>(span.start),
      static_cast<std::size_t>(span.end - span.start)
  );
}

// Words as segment finds them, case-folded, then stemmed when Snowball knows the language.
// segment's words, case-folded, and stemmed too when [stem] and the language has a stemmer.
Tokenization word_tokens(const TokenizeRequest& request, bool stem) {
  const auto& input = request.text;
  const auto words = segment({input, request.language}).words;
  std::vector<std::string> folded;
  folded.reserve(words.size());
  for (const auto& word : words)
    folded.push_back(holder::text::caseless_key(piece(input, word)));
  auto stems = stem && request.language ? holder::text::snowball_stems(*request.language, folded)
                                        : std::nullopt;
  Tokenization result{
      stem ? TokenizationScheme::Stems : TokenizationScheme::Words,
      stem && !stems ? std::nullopt : request.language,
      {}
  };
  for (std::size_t i = 0; i < words.size(); ++i) {
    const auto& word = words[i];
    result.tokens.push_back(
        {word.start,
         word.end,
         piece(input, word),
         stems ? std::move((*stems)[i]) : std::move(folded[i])}
    );
  }
  return result;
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

Tokenization tokenize(const TokenizeRequest& request) {
  const auto& input = request.text;
  if (input.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to tokenize.");
  if (request.scheme == TokenizeRequestScheme::Words) return word_tokens(request, false);
  if (request.scheme == TokenizeRequestScheme::Stems) return word_tokens(request, true);
  // index doesn't depend on language.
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
