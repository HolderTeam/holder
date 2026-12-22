#include "api/KeyphraseText.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {

void check_keyphrase_request(std::int32_t limit, std::int32_t max_words) {
  if (limit < 1 || limit > 100) throw InvalidArgument("limit must be from 1 to 100.");
  if (max_words < 1 || max_words > 5) throw InvalidArgument("max_words must be from 1 to 5.");
}

namespace {

// [plain]'s tokens; with [parsed], the plain text of Markdown, with each byte's source and weight.
KeyphraseText read_keyphrase_text(
    const std::string& plain,
    const holder::text::MarkdownText* parsed,
    const std::optional<std::string>& language
) {
  const bool markdown = parsed != nullptr;
  // tokenize checks the text, and the language, the same way.
  KeyphraseText out;
  out.tokenized = tokenize({plain, language, TokenizeRequestScheme::Stems});
  out.tokens.reserve(out.tokenized.tokens.size());
  std::size_t next_break = 0;
  std::size_t previous_end = 0;
  for (auto& token : out.tokenized.tokens) {
    const auto start = static_cast<std::size_t>(token.start);
    const auto end = static_cast<std::size_t>(token.end);
    holder::text::KeyphraseToken found;
    found.source = {start, end};
    found.start = start;
    found.unit = token.kind == TokenKind::Word || token.kind == TokenKind::Number;
    found.number = token.kind == TokenKind::Number;
    found.stopword = token.stopword;
    if (markdown) {
      // Tokens hold only kept bytes: markup and left-out text are whitespace in plain.
      found.source = {parsed->source[start], parsed->source_end[end - 1]};
      found.weight = *std::max_element(
          parsed->weight.begin() + static_cast<std::ptrdiff_t>(start),
          parsed->weight.begin() + static_cast<std::ptrdiff_t>(end)
      );
      while (next_break < parsed->breaks.size() && parsed->breaks[next_break] <= start) {
        if (parsed->breaks[next_break] >= previous_end) found.breaks_before = true;
        ++next_break;
      }
    }
    previous_end = end;
    found.text = std::move(token.text);
    found.normalized = std::move(token.normalized);
    out.tokens.push_back(std::move(found));
  }
  out.tokenized.tokens.clear();
  for (const auto& sentence : out.tokenized.sentences.value_or(std::vector<Span>{}))
    out.sentences.push_back(
        {static_cast<std::size_t>(sentence.start), static_cast<std::size_t>(sentence.end)}
    );
  return out;
}

} // namespace

KeyphraseText keyphrase_text(
    const std::string& text,
    bool markdown,
    const std::optional<std::string>& language
) {
  if (text.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to read.");
  if (markdown) return keyphrase_text(holder::text::markdown_text(text), language);
  return read_keyphrase_text(text, nullptr, language);
}

KeyphraseText keyphrase_text(
    const holder::text::MarkdownText& parsed,
    const std::optional<std::string>& language
) {
  if (parsed.text.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to read.");
  return read_keyphrase_text(parsed.text, &parsed, language);
}

Keyphrases extract_keyphrases(const KeyphraseRequest& request) {
  check_keyphrase_request(request.limit, request.max_words);
  auto read = keyphrase_text(
      request.text,
      request.format == KeyphraseRequestFormat::Markdown,
      request.language
  );
  Keyphrases result{
      request.language,
      std::move(read.tokenized.stemmer),
      std::move(read.tokenized.stopwords),
      read.tokenized.segmenter.value_or(""),
      holder::text::kKeyphraseVersion,
      read.tokenized.version,
      std::move(read.tokenized.unicode_version),
      {}
  };
  for (auto& found : holder::text::rank_keyphrases(
           read.tokens,
           read.sentences,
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
