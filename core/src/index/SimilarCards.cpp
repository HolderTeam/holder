#include "index/SimilarCards.h"

#include "card/CardRepo.h"
#include "platform/Tx.h"
#include "platform/UserWork.h"
#include "text/Keyphrases.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace holder::index {
namespace {

// The most candidates the search index gives, and how many cards are compared between checks for
// people's work.
constexpr std::int64_t kCandidates = 100;
constexpr std::size_t kBatch = 16;
constexpr std::size_t kMaxShared = 5;

class Statement {
 public:
  Statement(sqlite3* db, const std::string& sql)
      : db_(db) {
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK)
      fail(); // LCOV_EXCL_LINE
  }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;
  ~Statement() { sqlite3_finalize(stmt_); }

  Statement& bind(int index, const std::string& value) {
    sqlite3_bind_text(stmt_, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    return *this;
  }
  Statement& bind(int index, std::int64_t value) {
    sqlite3_bind_int64(stmt_, index, value);
    return *this;
  }
  // The next row, or false when there are none left; then ready to run again.
  bool step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) return true;
    if (rc != SQLITE_DONE) fail(); // LCOV_EXCL_LINE
    sqlite3_reset(stmt_);
    return false;
  }
  void reset() { sqlite3_reset(stmt_); }
  std::int64_t integer(int column) const { return sqlite3_column_int64(stmt_, column); }
  std::string text(int column) const {
    const auto* value = sqlite3_column_text(stmt_, column);
    return value ? std::string(
                       reinterpret_cast<const char*>(value),
                       static_cast<std::size_t>(sqlite3_column_bytes(stmt_, column))
                   )
                 : std::string();
  }

 private:
  [[noreturn]] void fail() const { // LCOV_EXCL_START
    throw std::runtime_error(std::string("similar cards failed: ") + sqlite3_errmsg(db_));
  } // LCOV_EXCL_STOP

  sqlite3* db_;
  sqlite3_stmt* stmt_ = nullptr;
};

struct CountedSet {
  std::int64_t id = 0;
  std::int64_t cards = 0;
};

std::optional<CountedSet> find_set(
    sqlite3* db,
    const std::string& project_id,
    const TermSetKey& key
) {
  Statement read(
      db,
      "SELECT set_id, card_count FROM term_sets WHERE project_id = ? AND segmenter = ? AND "
      "language = ? AND version = ? AND unicode_version = ?;"
  );
  read.bind(1, project_id)
      .bind(2, key.segmenter)
      .bind(3, key.language)
      .bind(4, std::int64_t{key.version})
      .bind(5, key.unicode_version);
  if (!read.step()) return std::nullopt;
  return CountedSet{read.integer(0), read.integer(1)};
}

// How rare each term is across the set, read once each.
class Rarities {
 public:
  Rarities(sqlite3* db, const CountedSet& set)
      : set_(set),
        read_(db, "SELECT cards FROM term_totals WHERE set_id = ? AND term = ?;") {}

  // All of them at once, for a comparison that will need most.
  void load_all(sqlite3* db) {
    Statement read(db, "SELECT term, cards FROM term_totals WHERE set_id = ?;");
    read.bind(1, set_.id);
    while (read.step())
      known_.emplace(read.text(0), holder::text::term_rarity(set_.cards, read.integer(1)));
  }

  double of(const std::string& term) {
    if (const auto found = known_.find(term); found != known_.end()) return found->second;
    read_.bind(1, set_.id).bind(2, term);
    const auto cards = read_.step() ? read_.integer(0) : 0;
    read_.reset();
    return known_.emplace(term, holder::text::term_rarity(set_.cards, cards)).first->second;
  }

 private:
  CountedSet set_;
  Statement read_;
  std::unordered_map<std::string, double> known_;
};

double weight(std::int64_t occurrences, double rarity) {
  return (1 + std::log(static_cast<double>(occurrences))) * rarity;
}

// Any of [words] in a card's title or body, not in its listed tags.
std::string match_any(const std::vector<std::string>& words) {
  std::string out = "{title body} : (";
  for (std::size_t i = 0; i < words.size(); ++i) {
    out += i == 0 ? "\"" : " OR \"";
    for (const char c : words[i]) {
      if (c == '"') out += '"';
      out += c;
    }
    out += '"';
  }
  return out + ")";
}

// Only cards of the types the main views show: a reply repeats its prompt's words, so replies would
// push out what the person wrote.
std::vector<std::string> candidates(
    sqlite3* db,
    const CountedSet& set,
    const SimilarityQuery& query
) {
  std::vector<std::string> out;
  if (query.words.empty()) {
    Statement read(
        db,
        "SELECT t.card_id FROM term_set_cards t JOIN cards c ON c.card_id = t.card_id "
        "WHERE t.set_id = ? AND " +
            holder::card::listed_types("c.card_type") + " ORDER BY t.card_id;"
    );
    read.bind(1, set.id);
    while (read.step())
      out.push_back(read.text(0));
    return out;
  }
  Statement read(
      db,
      "SELECT card_id FROM cards_fts WHERE cards_fts MATCH ? AND project_id = ? AND card_id IN "
      "(SELECT card_id FROM cards WHERE project_id = ? AND " +
          holder::card::listed_types("card_type") + ") ORDER BY rank LIMIT ?;"
  );
  // One more, as the card itself is usually the best match.
  read.bind(1, match_any(query.words))
      .bind(2, query.project_id)
      .bind(3, query.project_id)
      .bind(4, kCandidates + 1);
  while (read.step())
    out.push_back(read.text(0));
  return out;
}

} // namespace

SimilarMatches find_similar(
    holder::platform::Db& handle,
    const TermSetKey& key,
    const SimilarityQuery& query,
    std::size_t limit
) {
  sqlite3* db = handle.handle();
  SimilarMatches out;
  holder::platform::Tx tx(handle, holder::platform::Tx::Mode::Read);
  const auto set = find_set(db, query.project_id, key);
  if (!set) return out;
  out.counted_cards = set->cards;

  Rarities rarities(db, *set);
  if (query.words.empty()) rarities.load_all(db);
  std::unordered_map<std::string, double> weights;
  double query_length = 0;
  for (const auto& [term, occurrences] : query.terms) {
    const double value = weight(occurrences, rarities.of(term));
    weights.emplace(term, value);
    query_length += value * value;
  }
  query_length = std::sqrt(query_length);

  Statement live(
      db,
      "SELECT title FROM cards WHERE card_id = ? AND project_id = ? AND deleted_at IS NULL;"
  );
  Statement counts(
      db,
      "SELECT term, occurrences FROM term_card_counts WHERE set_id = ? AND card_id = ? "
      "ORDER BY term;"
  );
  out.finished = true;
  std::size_t compared = 0;
  for (const auto& card_id : candidates(db, *set, query)) {
    if (card_id == query.card_id) continue;
    if (compared > 0 && compared % kBatch == 0 && holder::platform::user_work_waiting()) {
      out.finished = false;
      break;
    }
    ++compared;
    double dot = 0;
    double length = 0;
    std::vector<std::pair<double, std::string>> shared;
    counts.bind(1, set->id).bind(2, card_id);
    while (counts.step()) {
      auto term = counts.text(0);
      const double value = weight(counts.integer(1), rarities.of(term));
      length += value * value;
      const auto mine = weights.find(term);
      if (mine == weights.end()) continue;
      const double product = value * mine->second;
      dot += product;
      if (!query.plain.contains(term)) shared.emplace_back(product, std::move(term));
    }
    if (shared.empty()) continue;
    live.bind(1, card_id).bind(2, query.project_id);
    if (!live.step()) continue;
    SimilarMatch match{card_id, live.text(0), 0, {}};
    live.reset();
    match.score = std::min(1.0, dot / (std::sqrt(length) * query_length));
    std::sort(shared.begin(), shared.end(), [](const auto& a, const auto& b) {
      return std::tuple(-a.first, a.second) < std::tuple(-b.first, b.second);
    });
    if (shared.size() > kMaxShared) shared.resize(kMaxShared);
    for (auto& [product, term] : shared)
      match.shared.push_back(std::move(term));
    out.cards.push_back(std::move(match));
  }
  std::sort(out.cards.begin(), out.cards.end(), [](const auto& a, const auto& b) {
    return std::tuple(-a.score, a.card_id) < std::tuple(-b.score, b.card_id);
  });
  if (out.cards.size() > limit) out.cards.resize(limit);
  tx.commit();
  return out;
}

} // namespace holder::index
