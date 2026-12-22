#pragma once

#include "text/Segment.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace holder::text {

/// Raised whenever candidates, scoring or merging change, as the contract's reference does.
inline constexpr std::int32_t kKeyphraseVersion = 1;

/// Phrases whose keys share at least this Dice coefficient of character trigrams are
/// near-duplicates.
inline constexpr double kKeyphraseSimilarity = 0.8;

/// One token, as tokenize's stems scheme gives it, with where it lies in the source.
struct KeyphraseToken {
  TextSpan source; ///< Its bytes in the source text.
  std::size_t start = 0; ///< Where it starts in the text sentences divide, to find its sentence.
  std::string text; ///< As written.
  std::string normalized;
  bool unit = false; ///< A word or a number: what phrases are made of.
  bool number = false;
  bool stopword = false;
  bool breaks_before = false; ///< Markdown divides it from the token before.
  double weight = 1.0; ///< More for headings, emphasis and link text.
};

struct FoundKeyphrase {
  std::string text;
  std::string key;
  double score = 0;
  std::vector<TextSpan> occurrences;
};

/// The best [limit] phrases of up to [max_words] words, best first: Holder's own algorithm,
/// after YAKE's published description (Campos et al., 2020). contract/test_support's
/// keyphrase_reference.py is the same algorithm in Python, which conformance compares with.
/// [rarity], when given, divides each term's score: lower scores are better, so rarer terms
/// rank higher. A term it lacks keeps its score.
std::vector<FoundKeyphrase> rank_keyphrases(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences,
    std::size_t limit,
    std::size_t max_words,
    const std::unordered_map<std::string, double>* rarity = nullptr
);

/// How much rarer than usual a term is across [counted] cards when [cards] of them hold it:
/// 1 + ln((counted + 1) / (cards + 1)), so 1 for a term on every card.
double term_rarity(std::int64_t counted, std::int64_t cards);

/// Markdown's text as plain text, for tokenizing, with where each byte came from.
struct MarkdownText {
  std::string text; ///< Blocks are divided by blank lines, and left-out code by a space.
  std::vector<std::size_t> source; ///< Each byte's offset in the Markdown; npos when added.
  /// Where each byte's source ends: past one byte, or past a whole character reference.
  std::vector<std::size_t> source_end;
  std::vector<double> weight; ///< Each byte's weight.
  std::vector<std::size_t> breaks; ///< Offsets, sorted, where no phrase may continue across.
};

/// [markdown]'s text: headings, emphasis and link text weigh more; code, HTML, link targets,
/// autolinks and markup are left out. Character references are read as what they stand for.
MarkdownText markdown_text(const std::string& markdown);

/// A card's text: [title] as plain text weighed as a top heading, then [body] as Markdown. Offsets
/// are those of title, two newlines, then body; no phrase runs from one into the other.
MarkdownText titled_markdown_text(const std::string& title, const std::string& body);

} // namespace holder::text
