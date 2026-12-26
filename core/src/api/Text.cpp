#include "api/Contract.h"

#include "text/MergeLines.h"
#include "text/Segment.h"
#include "text/Stem.h"
#include "text/Stopwords.h"
#include "text/Tokenize.h"
#include "text/Unicode.h"

#include <utf8proc.h>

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

// Each keycap a token of its own, whichever segmenter divided the text.
std::vector<Span> split_keycaps(std::string_view text, const std::vector<Span>& tokens) {
  std::vector<holder::text::TextSpan> found;
  found.reserve(tokens.size());
  for (const auto& token : tokens)
    found.push_back({static_cast<std::size_t>(token.start), static_cast<std::size_t>(token.end)});
  std::vector<Span> out;
  for (const auto& token : holder::text::split_keycaps(text, found))
    out.push_back(span(token));
  return out;
}

std::string piece(const std::string& text, const Span& span) {
  return text.substr(
      static_cast<std::size_t>(span.start),
      static_cast<std::size_t>(span.end - span.start)
  );
}

// Raised whenever a scheme's splitting, folding or stemming changes, so stored results are stale.
constexpr std::int32_t kTextVersion = 3;

TokenKind kind(std::string_view token) {
  switch (holder::text::token_kind(token)) {
  case holder::text::TokenKind::Word:
    return TokenKind::Word;
  case holder::text::TokenKind::Number:
    return TokenKind::Number;
  case holder::text::TokenKind::Punctuation:
    return TokenKind::Punctuation;
  case holder::text::TokenKind::Symbol:
    return TokenKind::Symbol;
  case holder::text::TokenKind::Emoji:
    return TokenKind::Emoji;
  }
  return TokenKind::Symbol;
}

bool folds(TokenKind kind) { return kind == TokenKind::Word || kind == TokenKind::Number; }

Tokenization tokenization(TokenizationScheme scheme, std::optional<std::string> language) {
  return {
      scheme,
      std::move(language),
      std::nullopt,
      std::nullopt,
      std::nullopt,
      kTextVersion,
      utf8proc_unicode_version(),
      {},
      std::nullopt
  };
}

// Every token segment finds, with its kind. Words and numbers are case-folded, and words are
// stemmed too when [stem] and Snowball knows the language; other kinds keep their text.
Tokenization segment_tokens(const TokenizeRequest& request, bool stem) {
  const auto& input = request.text;
  auto found = segment({input, request.language});
  std::vector<std::string> normalized;
  std::vector<TokenKind> kinds;
  std::vector<std::string> words;
  normalized.reserve(found.tokens.size());
  kinds.reserve(found.tokens.size());
  for (const auto& token : found.tokens) {
    auto text = piece(input, token);
    kinds.push_back(kind(text));
    normalized.push_back(folds(kinds.back()) ? holder::text::caseless_key(text) : std::move(text));
    if (kinds.back() == TokenKind::Word) words.push_back(normalized.back());
  }
  const auto stems = stem && request.language
                         ? holder::text::snowball_stems(*request.language, words)
                         : std::nullopt;
  const auto* stopwords = request.language ? holder::text::stopword_list(*request.language)
                                           : nullptr;
  auto result = tokenization(
      stem ? TokenizationScheme::Stems : TokenizationScheme::Segments,
      request.language
  );
  if (stems) result.stemmer = holder::text::primary_subtag(*request.language);
  if (stopwords) result.stopwords = std::string(stopwords->list);
  result.segmenter = std::move(found.segmenter);
  result.sentences = std::move(found.sentences);
  std::size_t word = 0;
  for (std::size_t i = 0; i < found.tokens.size(); ++i) {
    const auto& token = found.tokens[i];
    // Before stemming: the lists hold words as written, folded.
    const bool stopword = stopwords && kinds[i] == TokenKind::Word &&
                          stopwords->contains(normalized[i]);
    if (stems && kinds[i] == TokenKind::Word) normalized[i] = (*stems)[word++];
    result.tokens.push_back(
        {token.start, token.end, piece(input, token), kinds[i], std::move(normalized[i]), stopword}
    );
  }
  return result;
}

} // namespace

MergedText merge_text(const MergeTextRequest& request) {
  for (const auto* text : {&request.base, &request.mine, &request.theirs})
    if (!holder::text::valid_text(*text))
      throw InvalidArgument("Text must be valid UTF-8 without NUL characters.");
  return {holder::text::merge_lines(request.base, request.mine, request.theirs)};
}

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
    check_spans(result.tokens, text, "token");
    check_spans(result.sentences, text, "sentence");
    result.tokens = split_keycaps(text, result.tokens);
    return result;
  }
  const auto found = holder::text::fallback_segments(text);
  Segmentation result{std::string(holder::text::kFallbackSegmenter), {}, {}};
  for (const auto& token : holder::text::split_keycaps(text, found.tokens))
    result.tokens.push_back(span(token));
  for (const auto& sentence : found.sentences)
    result.sentences.push_back(span(sentence));
  return result;
}

Tokenization tokenize(const TokenizeRequest& request) {
  const auto& input = request.text;
  if (input.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to tokenize.");
  if (request.scheme == TokenizeRequestScheme::Segments) return segment_tokens(request, false);
  if (request.scheme == TokenizeRequestScheme::Stems) return segment_tokens(request, true);
  // index doesn't depend on language.
  auto result = tokenization(TokenizationScheme::Index, std::nullopt);
  for (auto& token : holder::text::index_tokens(input)) {
    auto text = input.substr(token.start, token.end - token.start);
    const auto token_kind = kind(text);
    result.tokens.push_back(
        {static_cast<std::int32_t>(token.start),
         static_cast<std::int32_t>(token.end),
         std::move(text),
         token_kind,
         std::move(token.normalized),
         false}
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
