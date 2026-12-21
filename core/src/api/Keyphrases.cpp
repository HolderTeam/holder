#include "api/Contract.h"

#include "text/Keyphrases.h"

#include <utf8proc.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {

Keyphrases extract_keyphrases(const KeyphraseRequest& request) {
  if (request.text.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to read.");
  if (request.limit < 1 || request.limit > 100)
    throw InvalidArgument("limit must be from 1 to 100.");
  if (request.max_words < 1 || request.max_words > 5)
    throw InvalidArgument("max_words must be from 1 to 5.");

  // Markdown is read as its plain text, with each byte's source and weight.
  const bool markdown = request.format == KeyphraseRequestFormat::Markdown;
  const auto parsed = markdown ? holder::text::markdown_text(request.text)
                               : holder::text::MarkdownText{};
  const auto& plain = markdown ? parsed.text : request.text;
  // tokenize checks the text, and the language, the same way.
  auto tokenized = tokenize({plain, request.language, TokenizeRequestScheme::Stems});

  std::vector<holder::text::KeyphraseToken> tokens;
  tokens.reserve(tokenized.tokens.size());
  std::size_t next_break = 0;
  std::size_t previous_end = 0;
  for (auto& token : tokenized.tokens) {
    const auto start = static_cast<std::size_t>(token.start);
    const auto end = static_cast<std::size_t>(token.end);
    holder::text::KeyphraseToken out;
    out.source = {start, end};
    out.start = start;
    out.unit = token.kind == TokenKind::Word || token.kind == TokenKind::Number;
    out.number = token.kind == TokenKind::Number;
    out.stopword = token.stopword;
    if (markdown) {
      // Tokens hold only kept bytes: markup and left-out text are whitespace in plain.
      out.source = {parsed.source[start], parsed.source[end - 1] + 1};
      out.weight = *std::max_element(
          parsed.weight.begin() + static_cast<std::ptrdiff_t>(start),
          parsed.weight.begin() + static_cast<std::ptrdiff_t>(end)
      );
      while (next_break < parsed.breaks.size() && parsed.breaks[next_break] <= start) {
        if (parsed.breaks[next_break] >= previous_end) out.breaks_before = true;
        ++next_break;
      }
    }
    previous_end = end;
    out.text = std::move(token.text);
    out.normalized = std::move(token.normalized);
    tokens.push_back(std::move(out));
  }
  std::vector<holder::text::TextSpan> sentences;
  for (const auto& sentence : tokenized.sentences.value_or(std::vector<Span>{}))
    sentences.push_back(
        {static_cast<std::size_t>(sentence.start), static_cast<std::size_t>(sentence.end)}
    );

  Keyphrases result{
      request.language,
      std::move(tokenized.stemmer),
      std::move(tokenized.stopwords),
      tokenized.segmenter.value_or(""),
      holder::text::kKeyphraseVersion,
      tokenized.version,
      std::move(tokenized.unicode_version),
      {}
  };
  for (auto& found : holder::text::rank_keyphrases(
           tokens,
           sentences,
           static_cast<std::size_t>(request.limit),
           static_cast<std::size_t>(request.max_words)
       )) {
    Keyphrase phrase{std::move(found.text), std::move(found.key), found.score, {}};
    for (const auto& occurrence : found.occurrences)
      phrase.occurrences.push_back(
          {static_cast<std::int32_t>(occurrence.start), static_cast<std::int32_t>(occurrence.end)}
      );
    result.keyphrases.push_back(std::move(phrase));
  }
  return result;
}

} // namespace holder::contract
