#pragma once

#include "text/Segment.h"

#include <cstddef>
#include <cstdint>
#include <string>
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
std::vector<FoundKeyphrase> rank_keyphrases(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences,
    std::size_t limit,
    std::size_t max_words
);

/// Markdown's text as plain text, for tokenizing, with where each byte came from.
struct MarkdownText {
  std::string text; ///< Blocks are divided by blank lines, and left-out code by a space.
  std::vector<std::size_t> source; ///< Each byte's offset in the Markdown; npos when added.
  std::vector<double> weight; ///< Each byte's weight.
  std::vector<std::size_t> breaks; ///< Offsets, sorted, where no phrase may continue across.
};

/// [markdown]'s text: headings, emphasis and link text weigh more; code, HTML, link targets,
/// autolinks and markup are left out.
MarkdownText markdown_text(const std::string& markdown);

} // namespace holder::text
