#include "index/Reindexer.h"

#include "card/CardFrontMatter.h"
#include "card/CardStore.h"
#include "git/RepoLocks.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "project/ProjectRepo.h"

#include <spdlog/spdlog.h>

#include <sqlite3.h>

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::index {
namespace {

void throw_sqlite(sqlite3* db, const std::string& what) {
  const char* msg = db ? sqlite3_errmsg(db) : "unknown sqlite error";
  throw std::runtime_error(what + ": " + msg);
}

struct StatementDeleter {
  void operator()(sqlite3_stmt* stmt) const noexcept {
    if (stmt) {
      sqlite3_finalize(stmt);
    }
  }
};

using StatementPtr = std::unique_ptr<sqlite3_stmt, StatementDeleter>;

StatementPtr prepare_statement(sqlite3* db, const char* sql, const std::string& what) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db, what);
  }
  return StatementPtr(stmt);
}

std::string column_text(sqlite3_stmt* stmt, int column) {
  const auto* text = sqlite3_column_text(stmt, column);
  return text ? reinterpret_cast<const char*>(text) : "";
}

struct LiveCard {
  std::string project_id;
  std::string title;
  std::string rel_path;
};

std::map<std::string, LiveCard> live_cards(holder::platform::Db& db) {
  static constexpr const char* SQL = "SELECT card_id, project_id, title, rel_path "
                                     "FROM cards WHERE deleted_at IS NULL;";
  auto stmt = prepare_statement(db.handle(), SQL, "prepare reindex cards failed");
  std::map<std::string, LiveCard> out;
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) return out;
    if (rc != SQLITE_ROW) throw_sqlite(db.handle(), "reindex cards failed"); // LCOV_EXCL_LINE
    out[column_text(stmt.get(), 0)] = {
        column_text(stmt.get(), 1),
        column_text(stmt.get(), 2),
        column_text(stmt.get(), 3)
    };
  }
}

std::map<std::string, std::vector<sqlite3_int64>> indexed_cards(holder::platform::Db& db) {
  static constexpr const char* SQL = "SELECT rowid, card_id FROM cards_fts;";
  auto stmt = prepare_statement(db.handle(), SQL, "prepare scan cards_fts failed");
  std::map<std::string, std::vector<sqlite3_int64>> out; // Normally one row each.
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) return out;
    if (rc != SQLITE_ROW) throw_sqlite(db.handle(), "scan cards_fts failed");
    out[column_text(stmt.get(), 1)].push_back(sqlite3_column_int64(stmt.get(), 0));
  }
}

// Each card's text revision, which every save's index update raises: one that moved was saved.
std::map<std::string, sqlite3_int64> text_revisions(holder::platform::Db& db) {
  static constexpr const char* SQL = "SELECT card_id, revision FROM card_text_revisions;";
  auto stmt = prepare_statement(db.handle(), SQL, "prepare card text revisions failed");
  std::map<std::string, sqlite3_int64> out;
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) return out;
    if (rc != SQLITE_ROW) throw_sqlite(db.handle(), "card text revisions failed");
    out[column_text(stmt.get(), 0)] = sqlite3_column_int64(stmt.get(), 1);
  }
}

void delete_row(holder::platform::Db& db, sqlite3_int64 row) {
  auto stmt = prepare_statement(
      db.handle(),
      "DELETE FROM cards_fts WHERE rowid = ?;",
      "prepare delete cards_fts failed"
  );
  sqlite3_bind_int64(stmt.get(), 1, row);
  if (sqlite3_step(stmt.get()) != SQLITE_DONE) throw_sqlite(db.handle(), "delete cards_fts failed");
}

void insert_row(
    holder::platform::Db& db,
    const std::string& card_id,
    const LiveCard& card,
    const holder::card::CardText& text
) {
  auto stmt = prepare_statement(
      db.handle(),
      "INSERT INTO cards_fts(card_id, project_id, title, body, tags) VALUES(?, ?, ?, ?, ?);",
      "prepare insert cards_fts failed"
  );
  sqlite3_bind_text(stmt.get(), 1, card_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt.get(), 2, card.project_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt.get(), 3, card.title.c_str(), -1, SQLITE_TRANSIENT);
  const auto above = prompt_text(text.prompted);
  const auto body = above + text.content;
  sqlite3_bind_text(stmt.get(), 4, body.c_str(), -1, SQLITE_TRANSIENT);
  const auto tags = tags_text(text.tags);
  sqlite3_bind_text(stmt.get(), 5, tags.c_str(), -1, SQLITE_TRANSIENT);
  if (sqlite3_step(stmt.get()) != SQLITE_DONE) throw_sqlite(db.handle(), "insert cards_fts failed");
  auto start = prepare_statement(
      db.handle(),
      "INSERT INTO card_text_revisions(card_id, revision, body_start) VALUES(?, 0, ?) "
      "ON CONFLICT(card_id) DO UPDATE SET body_start = excluded.body_start;",
      "prepare body start failed"
  );
  sqlite3_bind_text(start.get(), 1, card_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(start.get(), 2, static_cast<sqlite3_int64>(above.size()));
  if (sqlite3_step(start.get()) != SQLITE_DONE) throw_sqlite(db.handle(), "body start failed");
}

// Records every card's row in the index after rows moved, without raising revisions.
void record_rows(holder::platform::Db& db) {
  db.exec("UPDATE card_text_revisions SET search_row = NULL;"
          "INSERT INTO card_text_revisions(card_id, revision, search_row) "
          "SELECT card_id, 0, max(rowid) FROM cards_fts WHERE card_id IS NOT NULL GROUP BY card_id "
          "ON CONFLICT(card_id) DO UPDATE SET search_row = excluded.search_row;");
}

// Each live card's text from its file, or nullopt when it can't be read: missing, unreadable, or
// encrypted with a key this device lacks. Each is read under its project's repository lock, as
// saves write, so a save's file is never read before the save has finished or been rolled back.
std::map<std::string, std::optional<holder::card::CardText>> read_texts(
    holder::platform::Db& db,
    holder::core::Fs* fs,
    const std::map<std::string, LiveCard>& cards
) {
  holder::project::ProjectRepo projects(db);
  std::map<std::string, std::optional<holder::model::Project>> found;
  std::map<std::string, std::shared_ptr<std::recursive_mutex>> locks;
  std::map<std::string, std::optional<holder::card::CardText>> out;
  for (const auto& [card_id, card] : cards) {
    auto known = found.find(card.project_id);
    if (known == found.end())
      known = found.emplace(card.project_id, projects.get(card.project_id)).first;
    const auto& project = known->second;
    auto& text = out[card_id];
    if (!project) continue;
    holder::model::Card model;
    model.card_id = card_id;
    model.project_id = card.project_id;
    model.rel_path = card.rel_path;
    auto& lock = locks[card.project_id];
    if (!lock) lock = holder::git::repo_mutex_for(path_from_utf8(project->root_path));
    try {
      const std::lock_guard guard(*lock);
      text = holder::card::read_card_text(*project, model, fs);
    } catch (const std::exception&) {
      text.reset();
    }
  }
  return out;
}

} // namespace

Reindexer::Reindexer(holder::platform::Db& db, holder::core::Fs* fs)
    : db_(db),
      fs_(fs) {}

void Reindexer::run() {
  holder::index::FtsIndexer fts(db_);
  // Card bodies come from their files, read before the write transaction: saves take their
  // repository lock before the database, so reading files inside it could deadlock with them. A
  // save that lands meanwhile raises its card's text revision, and its row is kept as the fresher.
  const auto before = live_cards(db_);
  const auto snapshot = indexed_cards(db_);
  const auto revisions = text_revisions(db_);
  const auto texts = read_texts(db_, fs_, before);

  // One write transaction for the rest: it waits its turn behind other writers instead of failing
  // when its open read can't become a write, and searches see the old index until it's replaced,
  // or keep it if the rebuild fails.
  holder::platform::Tx tx(db_);
  const auto live = live_cards(db_);
  const auto indexed = indexed_cards(db_);
  const auto revised = text_revisions(db_);
  for (const auto& [card_id, rows] : indexed) {
    if (!live.contains(card_id)) {
      for (const auto row : rows)
        delete_row(db_, row);
    }
  }
  std::size_t unread = 0;
  for (const auto& [card_id, card] : live) {
    const auto current = indexed.find(card_id);
    const auto earlier = snapshot.find(card_id);
    const auto read = texts.find(card_id);
    const auto was = revisions.find(card_id);
    const auto now = revised.find(card_id);
    const bool rewritten = (current == indexed.end()) != (earlier == snapshot.end()) ||
                           (was == revisions.end()) != (now == revised.end()) ||
                           (was != revisions.end() && was->second != now->second);
    if (rewritten || before.find(card_id) == before.end()) {
      if (current == indexed.end()) insert_row(db_, card_id, card, {});
      continue;
    }
    if (read == texts.end() || !read->second) {
      ++unread;
      // Keep what the index holds; a card it lacks gets its title at least.
      if (current == indexed.end()) insert_row(db_, card_id, card, {});
      continue;
    }
    if (current != indexed.end()) {
      for (const auto row : current->second)
        delete_row(db_, row);
    }
    insert_row(db_, card_id, card, *read->second);
  }
  record_rows(db_);
  if (unread > 0) spdlog::warn("Reindex kept the indexed text of {} unreadable cards", unread);
  // Rows rewritten here don't raise revisions, so term statistics start again.
  db_.exec("DELETE FROM term_sets;");

  db_.exec("DELETE FROM ai_fts;");
  {
    static constexpr const char* SQL = "SELECT m.message_id, m.thread_id, t.project_id, m.content "
                                       "FROM ai_messages m "
                                       "JOIN ai_threads t ON t.thread_id = m.thread_id;";
    auto stmt = prepare_statement(db_.handle(), SQL, "prepare reindex ai messages failed");

    while (true) {
      const int rc = sqlite3_step(stmt.get());
      if (rc == SQLITE_ROW) {
        const auto* message_id = sqlite3_column_text(stmt.get(), 0);
        const auto* thread_id = sqlite3_column_text(stmt.get(), 1);
        const auto* project_id = sqlite3_column_text(stmt.get(), 2);
        const auto* content = sqlite3_column_text(stmt.get(), 3);

        const std::string message_id_str = message_id ? reinterpret_cast<const char*>(message_id)
                                                      : "";
        const std::string thread_id_str = thread_id ? reinterpret_cast<const char*>(thread_id) : "";
        const std::string project_id_str = project_id ? reinterpret_cast<const char*>(project_id)
                                                      : "";
        const std::string content_str = content ? reinterpret_cast<const char*>(content) : "";

        fts.upsert_message(message_id_str, thread_id_str, project_id_str, content_str);
        continue;
      }
      if (rc == SQLITE_DONE) break;
      throw_sqlite(db_.handle(), "reindex ai messages failed"); // LCOV_EXCL_LINE
    }
  }

  fts.rebuild_resources();
  tx.commit();
}

} // namespace holder::index
