#pragma once

#include "index/TermCounts.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace holder::index {

/// A card to compare with its project's others.
struct SimilarityQuery {
  std::string project_id;
  std::string card_id;
  std::map<std::string, std::int64_t> terms; ///< Its terms, with how often each occurs.
  std::set<std::string> plain; ///< Those that say little, such as stopwords.
  /// Words to find candidates by in the search index, or none to compare every counted card.
  std::vector<std::string> words;
};

struct SimilarMatch {
  std::string card_id;
  std::string title;
  double score = 0; ///< The cosine of the two cards' term weights.
  std::vector<std::string>
      shared; ///< Terms both have that aren't plain, those counting most first.
};

struct SimilarMatches {
  std::vector<SimilarMatch> cards; ///< Highest score first, then by card ID.
  std::int64_t counted_cards = 0; ///< How many cards the counts described.
  bool finished = false; ///< False when it stopped for people's work, or had no counts.
};

/// Up to [limit] of the project's live cards, of the types the main views show, that share a term
/// with [query] that isn't plain, by the counts kept for [key]. A term weighs (1 + ln occurrences)
/// * term_rarity. Reads only, in one snapshot, and stops early while people's work is waiting.
SimilarMatches find_similar(
    holder::platform::Db& db,
    const TermSetKey& key,
    const SimilarityQuery& query,
    std::size_t limit
);

} // namespace holder::index
