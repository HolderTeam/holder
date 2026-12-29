#pragma once

#include "platform/Db.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace holder::index {

/// The tokeniser a set of counts follows: terms from different ones don't compare.
struct TermSetKey {
  std::string segmenter;
  std::string language; ///< The primary subtag counts were built with, or empty for none.
  std::int32_t version = 0;
  std::string unicode_version;
};

struct TermCount {
  std::int64_t cards = 0;
  std::int64_t occurrences = 0;
};

struct TermTotals {
  std::int64_t live_cards = 0;
  std::int64_t counted_cards = 0;
  std::int64_t distinct_terms = 0;
  std::int64_t occurrences = 0;
  bool complete = false;
  std::vector<TermCount> terms; ///< In the order asked for.
};

/// Each term in a card's title and body, with how often it occurs.
using CardTermCounter = std::function<
    std::map<std::string, std::int64_t>(const std::string& title, const std::string& body)>;

/// Term statistics over each project's live cards, as search indexes them: derived tables in
/// SQLite, brought up to date when read.
/// A card's text as read at [revision]: a lookup given one is complete only when its counts hold
/// that card at that revision, so they count the very text read.
struct CountedText {
  std::string card_id;
  std::int64_t revision = 0;
};

class TermCounts {
 public:
  static constexpr std::size_t kMaxSets = 8; ///< Per project; the least recently used goes.

  /// Each save changes at most [chunk] cards, and stops adding cards once the rows it removes and
  /// writes reach [chunk_terms]: always at least one card. Cards no longer live leave the same way.
  explicit TermCounts(
      holder::platform::Db& db,
      std::size_t chunk = 64,
      std::size_t chunk_terms = 2000
  );

  /// [terms]' counts in [project_id]'s set for [key], first counting the cards that changed
  /// since: at least one, then until [deadline], which a lookup passes by at most one card's
  /// counting and one save. Cards are read and counted outside any
  /// transaction, then saved in short ones, chunk by chunk; a card whose text changes meanwhile
  /// waits for the next read. Totals always describe exactly the cards counted, and are complete
  /// when those are the live cards at their revisions. A set dropped meanwhile, by eviction, a
  /// rebuild or a reindex, takes no more writes: the result is then empty and incomplete. Until
  /// cards that left are removed, the result is empty and incomplete too, never counting them.
  TermTotals lookup(
      const std::string& project_id,
      const TermSetKey& key,
      const CardTermCounter& count,
      const std::vector<std::string>& terms,
      std::chrono::steady_clock::time_point deadline,
      const std::optional<CountedText>& with = std::nullopt
  );

  /// [terms]' counts as [lookup] would give them, counting nothing and writing nothing: a set
  /// never made, or behind its cards, is incomplete. For a caller that may not write.
  TermTotals peek(
      const std::string& project_id,
      const TermSetKey& key,
      const std::vector<std::string>& terms,
      const std::optional<CountedText>& with = std::nullopt
  );

 private:
  holder::platform::Db& db_;
  std::size_t chunk_;
  std::size_t chunk_terms_;
};

/// A card's title, prompt and body as search indexes them.
struct IndexedCardText {
  std::string title;
  std::optional<std::string> card_type;
  std::string prompt; ///< Empty without one.
  std::string body;
  std::int64_t revision = 0; ///< The text's revision, as term counts record it.
};

/// [card_id]'s indexed text, or none when it is not a live card in [project_id]. A live card
/// without an indexed row, such as one that could not be read, has its title and no body.
std::optional<IndexedCardText> indexed_card_text(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
);

} // namespace holder::index
