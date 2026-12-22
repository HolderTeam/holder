#include "index/TermCounts.h"

#include "platform/Tx.h"
#include "platform/UserWork.h"

#include <sqlite3.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace holder::index {
namespace {

struct Finalize {
  void operator()(sqlite3_stmt* stmt) const { sqlite3_finalize(stmt); }
};

class Statement {
 public:
  Statement(sqlite3* db, const char* sql)
      : db_(db) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) fail("prepare");
    stmt_.reset(stmt);
  }

  Statement& bind(int index, const std::string& value) {
    sqlite3_bind_text(stmt_.get(), index, value.c_str(), -1, SQLITE_TRANSIENT);
    return *this;
  }
  Statement& bind(int index, std::int64_t value) {
    sqlite3_bind_int64(stmt_.get(), index, value);
    return *this;
  }

  /// The next row, or false when there are none left; then ready to run again.
  bool step() {
    const int rc = sqlite3_step(stmt_.get());
    if (rc == SQLITE_ROW) return true;
    if (rc != SQLITE_DONE) fail("step");
    sqlite3_reset(stmt_.get());
    return false;
  }
  /// Runs a statement that returns no rows; the number of rows it changed.
  int run() {
    while (step()) {
    }
    return sqlite3_changes(db_);
  }
  void reset() { sqlite3_reset(stmt_.get()); }

  std::int64_t integer(int column) const { return sqlite3_column_int64(stmt_.get(), column); }
  std::string text(int column) const {
    const auto* value = sqlite3_column_text(stmt_.get(), column);
    return value ? std::string(
                       reinterpret_cast<const char*>(value),
                       static_cast<std::size_t>(sqlite3_column_bytes(stmt_.get(), column))
                   )
                 : std::string();
  }

 private:
  [[noreturn]] void fail(const char* what) const {
    throw std::runtime_error(
        std::string("term statistics ") + what + " failed: " + sqlite3_errmsg(db_)
    );
  }

  sqlite3* db_;
  std::unique_ptr<sqlite3_stmt, Finalize> stmt_;
};

std::int64_t next_use(sqlite3* db) {
  Statement next(db, "SELECT coalesce(max(used), 0) + 1 FROM term_sets;");
  next.step();
  const auto out = next.integer(0);
  next.reset();
  return out;
}

// The set for [key], made if need be, marked most recently used. Sets from another scheme or
// Unicode version can never be asked for again, so they go.
// Whether [set] still exists: eviction, a rebuild or a reindex may drop it between transactions,
// and its ID is never reused.
bool set_exists(sqlite3* db, std::int64_t set) {
  Statement read(db, "SELECT 1 FROM term_sets WHERE set_id = ?;");
  read.bind(1, set);
  return read.step();
}

std::int64_t find_set(sqlite3* db, const std::string& project_id, const TermSetKey& key) {
  Statement(
      db,
      "DELETE FROM term_sets WHERE project_id = ? AND (version != ? OR unicode_version != ?);"
  )
      .bind(1, project_id)
      .bind(2, std::int64_t{key.version})
      .bind(3, key.unicode_version)
      .run();
  Statement find(
      db,
      "SELECT set_id FROM term_sets WHERE project_id = ? AND segmenter = ? AND language = ? "
      "AND version = ? AND unicode_version = ?;"
  );
  find.bind(1, project_id)
      .bind(2, key.segmenter)
      .bind(3, key.language)
      .bind(4, std::int64_t{key.version})
      .bind(5, key.unicode_version);
  std::optional<std::int64_t> set;
  if (find.step()) set = find.integer(0);
  find.reset();
  if (set) {
    // Only when another set is more recent: a repeat read then writes nothing, and on a phone
    // a write to commit is a flash sync.
    Statement(
        db,
        "UPDATE term_sets SET used = (SELECT max(used) + 1 FROM term_sets) "
        "WHERE set_id = ? AND used < (SELECT max(used) FROM term_sets);"
    )
        .bind(1, *set)
        .run();
    return *set;
  }
  const auto used = next_use(db);
  Statement oldest(
      db,
      "SELECT set_id FROM term_sets WHERE project_id = ? ORDER BY used DESC LIMIT -1 OFFSET ?;"
  );
  oldest.bind(1, project_id).bind(2, static_cast<std::int64_t>(TermCounts::kMaxSets - 1));
  std::vector<std::int64_t> evicted;
  while (oldest.step())
    evicted.push_back(oldest.integer(0));
  for (const auto id : evicted)
    Statement(db, "DELETE FROM term_sets WHERE set_id = ?;").bind(1, id).run();
  Statement(
      db,
      "INSERT INTO term_sets(project_id, segmenter, language, version, unicode_version, used) "
      "VALUES(?, ?, ?, ?, ?, ?);"
  )
      .bind(1, project_id)
      .bind(2, key.segmenter)
      .bind(3, key.language)
      .bind(4, std::int64_t{key.version})
      .bind(5, key.unicode_version)
      .bind(6, used)
      .run();
  return sqlite3_last_insert_rowid(db);
}

std::int64_t revision(Statement& read, const std::string& card_id) {
  read.bind(1, card_id);
  const auto out = read.step() ? read.integer(0) : 0;
  read.reset();
  return out;
}

// Swaps cards' counts in and out of one set, keeping its totals in step, within a transaction.
class SetWriter {
 public:
  SetWriter(sqlite3* db, std::int64_t set)
      : db_(db),
        set_(set),
        card_terms_(
            db,
            "SELECT term, occurrences FROM term_card_counts WHERE set_id = ? AND card_id = ?;"
        ),
        lower_(
            db,
            "UPDATE term_totals SET cards = cards - 1, occurrences = occurrences - ? "
            "WHERE set_id = ? AND term = ?;"
        ),
        drop_term_(db, "DELETE FROM term_totals WHERE set_id = ? AND term = ? AND cards <= 0;"),
        drop_card_terms_(db, "DELETE FROM term_card_counts WHERE set_id = ? AND card_id = ?;"),
        drop_card_(db, "DELETE FROM term_set_cards WHERE set_id = ? AND card_id = ?;"),
        raise_(
            db,
            "UPDATE term_totals SET cards = cards + 1, occurrences = occurrences + ? "
            "WHERE set_id = ? AND term = ?;"
        ),
        add_term_(
            db,
            "INSERT INTO term_totals(set_id, term, cards, occurrences) VALUES(?, ?, 1, ?);"
        ),
        add_card_term_(
            db,
            "INSERT INTO term_card_counts(set_id, card_id, term, occurrences) "
            "VALUES(?, ?, ?, ?);"
        ),
        add_card_(
            db,
            "INSERT INTO term_set_cards(set_id, card_id, revision, terms) VALUES(?, ?, ?, ?);"
        ) {}

  void remove(const std::string& card_id) {
    card_terms_.bind(1, set_).bind(2, card_id);
    std::vector<std::pair<std::string, std::int64_t>> terms;
    while (card_terms_.step())
      terms.emplace_back(card_terms_.text(0), card_terms_.integer(1));
    for (const auto& [term, occurrences] : terms) {
      lower_.bind(1, occurrences).bind(2, set_).bind(3, term).run();
      terms_ -= drop_term_.bind(1, set_).bind(2, term).run();
      occurrences_ -= occurrences;
    }
    drop_card_terms_.bind(1, set_).bind(2, card_id).run();
    cards_ -= drop_card_.bind(1, set_).bind(2, card_id).run();
  }

  void add(
      const std::string& card_id,
      std::int64_t revision,
      const std::map<std::string, std::int64_t>& terms
  ) {
    for (const auto& [term, occurrences] : terms) {
      add_card_term_.bind(1, set_).bind(2, card_id).bind(3, term).bind(4, occurrences).run();
      if (raise_.bind(1, occurrences).bind(2, set_).bind(3, term).run() == 0) {
        add_term_.bind(1, set_).bind(2, term).bind(3, occurrences).run();
        ++terms_;
      }
      occurrences_ += occurrences;
    }
    add_card_.bind(1, set_)
        .bind(2, card_id)
        .bind(3, revision)
        .bind(4, static_cast<std::int64_t>(terms.size()))
        .run();
    ++cards_;
  }

  void save_totals() {
    Statement(
        db_,
        "UPDATE term_sets SET card_count = card_count + ?, term_count = term_count + ?, "
        "occurrences = occurrences + ? WHERE set_id = ?;"
    )
        .bind(1, cards_)
        .bind(2, terms_)
        .bind(3, occurrences_)
        .bind(4, set_)
        .run();
  }

 private:
  sqlite3* db_;
  std::int64_t set_;
  std::int64_t cards_ = 0;
  std::int64_t terms_ = 0;
  std::int64_t occurrences_ = 0;
  Statement card_terms_;
  Statement lower_;
  Statement drop_term_;
  Statement drop_card_terms_;
  Statement drop_card_;
  Statement raise_;
  Statement add_term_;
  Statement add_card_term_;
  Statement add_card_;
};

struct CountedCard {
  std::string card_id;
  std::int64_t revision = 0;
  std::size_t old_terms = 0; // Its rows to remove first.
  std::map<std::string, std::int64_t> terms;
};

// [terms]' counts in [found], or none for no set. Checked in the same snapshot as the totals.
// Complete only when the counted cards are the live ones at their revisions: a card changed after
// its chunk was saved makes the result partial. Totals are given only when every counted card is
// live: until cleanup catches up, they would count cards that have left, so they are held back.
TermTotals totals(
    holder::platform::Db& handle,
    const std::string& project_id,
    std::optional<std::int64_t> found,
    const std::vector<std::string>& terms,
    const std::optional<CountedText>& with
) {
  sqlite3* db = handle.handle();
  const std::int64_t set = found.value_or(0);
  TermTotals out;
  holder::platform::Tx tx(handle, holder::platform::Tx::Mode::Read);
  bool usable = false;
  if (found && set_exists(db, set)) {
    Statement differ(
        db,
        "SELECT (SELECT count(*) FROM cards c "
        "  LEFT JOIN card_text_revisions r ON r.card_id = c.card_id "
        "  LEFT JOIN term_set_cards s ON s.set_id = ?1 AND s.card_id = c.card_id "
        "  WHERE c.project_id = ?2 AND c.deleted_at IS NULL "
        "  AND (s.card_id IS NULL OR s.revision != coalesce(r.revision, 0))), "
        "(SELECT count(*) FROM term_set_cards s WHERE s.set_id = ?1 AND NOT EXISTS ("
        "  SELECT 1 FROM cards c WHERE c.card_id = s.card_id AND c.project_id = ?2 "
        "  AND c.deleted_at IS NULL));"
    );
    differ.bind(1, set).bind(2, project_id);
    if (differ.step()) {
      usable = differ.integer(1) == 0;
      out.complete = usable && differ.integer(0) == 0;
    }
    if (out.complete && with) {
      Statement holds(
          db,
          "SELECT 1 FROM term_set_cards WHERE set_id = ? AND card_id = ? AND revision = ?;"
      );
      holds.bind(1, set).bind(2, with->card_id).bind(3, with->revision);
      out.complete = holds.step();
    }
  }
  {
    Statement read(db, "SELECT count(*) FROM cards WHERE project_id = ? AND deleted_at IS NULL;");
    read.bind(1, project_id);
    if (read.step()) out.live_cards = read.integer(0);
    read.reset();
  }
  if (!usable) {
    out.terms.resize(terms.size());
    tx.commit();
    return out;
  }
  {
    Statement read(
        db,
        "SELECT card_count, term_count, occurrences FROM term_sets WHERE set_id = ?;"
    );
    read.bind(1, set);
    if (read.step()) {
      out.counted_cards = read.integer(0);
      out.distinct_terms = read.integer(1);
      out.occurrences = read.integer(2);
    }
    read.reset();
  }
  Statement read(db, "SELECT cards, occurrences FROM term_totals WHERE set_id = ? AND term = ?;");
  for (const auto& term : terms) {
    read.bind(1, set).bind(2, term);
    TermCount count;
    if (read.step()) count = {read.integer(0), read.integer(1)};
    read.reset();
    out.terms.push_back(count);
  }
  tx.commit();
  return out;
}

} // namespace

TermCounts::TermCounts(holder::platform::Db& db, std::size_t chunk, std::size_t chunk_terms)
    : db_(db),
      chunk_(chunk == 0 ? 1 : chunk),
      chunk_terms_(chunk_terms == 0 ? 1 : chunk_terms) {}

TermTotals TermCounts::lookup(
    const std::string& project_id,
    const TermSetKey& key,
    const CardTermCounter& count,
    const std::vector<std::string>& terms,
    std::chrono::steady_clock::time_point deadline,
    const std::optional<CountedText>& with
) {
  sqlite3* db = db_.handle();
  std::int64_t set = 0;
  {
    holder::platform::Tx tx(db_);
    set = find_set(db, project_id, key);
    tx.commit();
  }

  // What to change: counted cards no longer live here, and live ones not counted at their
  // current revision. Checked against cards both ways, so removals that bypass the search index,
  // such as quarantine, still leave.
  std::map<std::string, std::int64_t> live;
  {
    Statement read(
        db,
        "SELECT c.card_id, coalesce(r.revision, 0) FROM cards c "
        "LEFT JOIN card_text_revisions r ON r.card_id = c.card_id "
        "WHERE c.project_id = ? AND c.deleted_at IS NULL;"
    );
    read.bind(1, project_id);
    while (read.step())
      live.emplace(read.text(0), read.integer(1));
  }
  // Each card with the rows it holds now, which a save removes.
  std::vector<std::pair<std::string, std::size_t>> gone;
  std::vector<std::pair<std::string, std::size_t>> pending;
  {
    std::map<std::string, std::pair<std::int64_t, std::size_t>> counted;
    Statement read(db, "SELECT card_id, revision, terms FROM term_set_cards WHERE set_id = ?;");
    read.bind(1, set);
    while (read.step())
      counted.emplace(
          read.text(0),
          std::pair{read.integer(1), static_cast<std::size_t>(read.integer(2))}
      );
    for (const auto& [card_id, row] : counted)
      if (!live.contains(card_id)) gone.emplace_back(card_id, row.second);
    for (const auto& [card_id, revision] : live) {
      const auto found = counted.find(card_id);
      if (found == counted.end())
        pending.emplace_back(card_id, 0);
      else if (found->second.first != revision)
        pending.emplace_back(card_id, found->second.second);
    }
  }
  // A save ends at chunk_ cards or chunk_terms_ rows removed and written, so each stays short.
  // Between saves and between cards, after at least one card, counting stops at the deadline or
  // when people's work is waiting, so a save waits at most one save of this.
  bool dropped = false; // The set went meanwhile: nothing more is written to it.
  bool out_of_time = false;
  bool progressed = false;
  const auto past_deadline = [&] {
    return progressed &&
           (std::chrono::steady_clock::now() >= deadline || holder::platform::user_work_waiting());
  };
  for (std::size_t i = 0; i < gone.size() && !dropped;) {
    if (past_deadline()) {
      out_of_time = true;
      break;
    }
    holder::platform::Tx tx(db_);
    if (!set_exists(db, set)) {
      dropped = true;
      tx.commit();
      break;
    }
    SetWriter writer(db, set);
    std::size_t cards = 0;
    std::size_t rows = 0;
    for (; i < gone.size() && cards < chunk_ && rows < chunk_terms_; ++i, ++cards) {
      writer.remove(gone[i].first);
      rows += gone[i].second;
    }
    writer.save_totals();
    tx.commit();
    progressed = true;
  }

  if (!pending.empty() && !dropped && !out_of_time) {
    // FTS5 has no index on card_id: find each row once, then read it by rowid.
    std::map<std::string, std::int64_t> rows;
    {
      Statement read(db, "SELECT rowid, card_id FROM cards_fts WHERE project_id = ?;");
      read.bind(1, project_id);
      while (read.step())
        rows.emplace(read.text(1), read.integer(0));
    }
    Statement current(db, "SELECT revision FROM card_text_revisions WHERE card_id = ?;");
    Statement by_row(db, "SELECT card_id, title, body FROM cards_fts WHERE rowid = ?;");
    Statement by_id(db, "SELECT title, body FROM cards_fts WHERE card_id = ? LIMIT 1;");
    Statement still_live(
        db,
        "SELECT 1 FROM cards WHERE card_id = ? AND project_id = ? AND deleted_at IS NULL;"
    );
    std::size_t i = 0;
    while (i < pending.size() && !out_of_time && !dropped) {
      std::vector<CountedCard> chunk;
      std::size_t chunk_terms = 0;
      for (; i < pending.size() && chunk.size() < chunk_ && chunk_terms < chunk_terms_; ++i) {
        if ((i > 0 || progressed) && (std::chrono::steady_clock::now() >= deadline ||
                                      holder::platform::user_work_waiting())) {
          out_of_time = true;
          break;
        }
        CountedCard card{pending[i].first, 0, pending[i].second, {}};
        // The revision before the text: text newer than its revision is recounted next time,
        // never the other way round.
        card.revision = revision(current, card.card_id);
        std::string title;
        std::string body;
        bool found = false;
        if (const auto row = rows.find(card.card_id); row != rows.end()) {
          by_row.bind(1, row->second);
          if (by_row.step() && by_row.text(0) == card.card_id) {
            title = by_row.text(1);
            body = by_row.text(2);
            found = true;
          }
          by_row.reset();
        }
        if (!found) {
          // Rewritten since the rows were found, or never indexed: no text is no terms.
          by_id.bind(1, card.card_id);
          if (by_id.step()) {
            title = by_id.text(0);
            body = by_id.text(1);
          }
          by_id.reset();
        }
        card.terms = count(title, body);
        chunk_terms += card.old_terms + card.terms.size();
        chunk.push_back(std::move(card));
      }
      // Stopped before counting a card: nothing to write, so no write lock to take.
      if (chunk.empty()) break;

      holder::platform::Tx tx(db_);
      if (!set_exists(db, set)) {
        dropped = true;
        tx.commit();
        break;
      }
      SetWriter writer(db, set);
      for (const auto& card : chunk) {
        still_live.bind(1, card.card_id).bind(2, project_id);
        const bool here = still_live.step();
        still_live.reset();
        // Changed meanwhile: the next read counts it.
        if (!here || revision(current, card.card_id) != card.revision) continue;
        writer.remove(card.card_id);
        writer.add(card.card_id, card.revision, card.terms);
      }
      writer.save_totals();
      tx.commit();
    }
  }

  return totals(db_, project_id, dropped ? std::nullopt : std::optional{set}, terms, with);
}

TermTotals TermCounts::peek(
    const std::string& project_id,
    const TermSetKey& key,
    const std::vector<std::string>& terms,
    const std::optional<CountedText>& with
) {
  std::optional<std::int64_t> set;
  {
    holder::platform::Tx tx(db_, holder::platform::Tx::Mode::Read);
    Statement find(
        db_.handle(),
        "SELECT set_id FROM term_sets WHERE project_id = ? AND segmenter = ? AND language = ? "
        "AND version = ? AND unicode_version = ?;"
    );
    find.bind(1, project_id)
        .bind(2, key.segmenter)
        .bind(3, key.language)
        .bind(4, std::int64_t{key.version})
        .bind(5, key.unicode_version);
    if (find.step()) set = find.integer(0);
    find.reset();
    tx.commit();
  }
  return totals(db_, project_id, set, terms, with);
}

std::optional<IndexedCardText> indexed_card_text(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  sqlite3* handle = db.handle();
  holder::platform::Tx tx(db, holder::platform::Tx::Mode::Read);
  Statement live(
      handle,
      "SELECT title FROM cards WHERE card_id = ? AND project_id = ? AND deleted_at IS NULL;"
  );
  live.bind(1, card_id).bind(2, project_id);
  if (!live.step()) return std::nullopt;
  IndexedCardText out{live.text(0), {}, 0};
  Statement row(handle, "SELECT title, body FROM cards_fts WHERE card_id = ? LIMIT 1;");
  row.bind(1, card_id);
  if (row.step()) out = {row.text(0), row.text(1), 0};
  Statement current(handle, "SELECT revision FROM card_text_revisions WHERE card_id = ?;");
  current.bind(1, card_id);
  if (current.step()) out.revision = current.integer(0);
  tx.commit();
  return out;
}

} // namespace holder::index
