#pragma once

// Vocabulary matching: where a text's words run as a vocabulary entry's do, such as a project's
// tags and card titles. Pure, on tokens already read, so it can be tested without a database.

#include "text/Keyphrases.h"

#include <cstddef>
#include <string>
#include <vector>

namespace holder::text {

/// One entry's words, in order.
struct VocabularyEntry {
  std::vector<std::string> stems; ///< As tokenize's stems scheme gives them.
  std::vector<std::string> folded; ///< As written, ignoring case (caseless_key).
  bool exact_only = false; ///< Matches only as written, ignoring case, such as a one-word title.
};

/// One place an entry occurs.
struct VocabularyOccurrence {
  TextSpan source; ///< Its bytes in the source text.
  double weight = 1.0; ///< The most any of its tokens weighs.
  bool exact = false; ///< Its words are the entry's as written, ignoring case.
};

/// Where one entry occurs, and whether any occurrence matched as written.
struct VocabularyMatch {
  std::size_t entry = 0; ///< Its index in the vocabulary.
  bool exact = false; ///< At least one occurrence's words as written, ignoring case.
  std::vector<VocabularyOccurrence> occurrences; ///< In text order.
};

/// Each entry of [vocabulary] that occurs in [tokens], in vocabulary order. An occurrence is the
/// entry's stems on consecutive words or numbers within one sentence, joined by nothing but
/// whitespace, -, _, / or an apostrophe, and not divided by Markdown. A token whose source lies
/// in [left_out], such as a card's own tags, divides words too. A match is exact when some
/// occurrence's words are the entry's as written, ignoring case; an exact_only entry counts only
/// those occurrences.
std::vector<VocabularyMatch> match_vocabulary(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences,
    const std::vector<TextSpan>& left_out,
    const std::vector<VocabularyEntry>& vocabulary
);

/// Leaves out each occurrence within a longer one of any match, so "Quartz Garden" doesn't also
/// mention "Garden", and the matches left with none; then sets each one's exact. Run once over
/// every match of one text, however they were found.
void keep_longest(std::vector<VocabularyMatch>& matches);

} // namespace holder::text
