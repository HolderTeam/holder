#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "index/Reindexer.h"
#include "platform/Db.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path find_schema_sql() {
#ifdef SCHEMA_SQL_PATH
  std::filesystem::path p = SCHEMA_SQL_PATH;
  if (std::filesystem::exists(p)) return p;
#endif
  namespace fs = std::filesystem;
  fs::path p1 = fs::current_path() / "schema" / "schema.sql";
  if (fs::exists(p1)) return p1;
  fs::path p2 = fs::current_path().parent_path() / "schema" / "schema.sql";
  if (fs::exists(p2)) return p2;
  throw std::runtime_error("schema.sql not found for tests");
}

std::filesystem::path make_temp_dir() {
  const auto base = std::filesystem::temp_directory_path();
  const auto suffix = std::to_string(
      static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())
  );
  auto dir = base / ("holder_reindex_test_" + suffix);
  std::filesystem::create_directories(dir);
  return dir;
}

void apply_schema(holder::platform::Db& db) {
  const auto schema_path = find_schema_sql();
  std::ifstream in(schema_path);
  REQUIRE(in.is_open());
  std::string sql((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  db.exec(sql);
}

int count_table(holder::platform::Db& db, const std::string& table) {
  const std::string sql = "SELECT count(*) FROM " + table + ";";
  sqlite3_stmt* stmt = nullptr;
  REQUIRE(sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK);
  int count = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    count = sqlite3_column_int(stmt, 0);
  }
  sqlite3_finalize(stmt);
  return count;
}

struct InterruptAfter {
  int remaining;
};

int sqlite_interrupt_after(void* data) {
  auto* interrupt = static_cast<InterruptAfter*>(data);
  if (interrupt == nullptr) return 0;
  if (interrupt->remaining <= 0) return 1;
  --interrupt->remaining;
  return 0;
}

} // namespace

TEST_CASE("Reindexer rebuilds FTS tables", "[reindex]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  holder::platform::Db db;
  db.open(db_path);
  apply_schema(db);

  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);");
  db.exec(
      "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, updated_at) "
      "VALUES('card-1', 'proj-1', 'Title', 'cards/aa/bb/card-1.md', 0.0, 1, 1);"
  );
  db.exec("INSERT INTO ai_threads(thread_id, project_id, title, created_at, updated_at) "
          "VALUES('thread-1', 'proj-1', 'Thread', 2, 2);");
  db.exec("INSERT INTO ai_messages(message_id, thread_id, role, source, content, created_at) "
          "VALUES('msg-1', 'thread-1', 'user', 'manual', 'Hello', 3);");
  db.exec("INSERT INTO resources(resource_id, project_id, type, label, created_at, updated_at) "
          "VALUES('res-1', 'proj-1', 'book', 'Field guide', 4, 4);");
  db.exec("INSERT INTO resource_metadata(resource_id, property, value_index, value) "
          "VALUES('res-1', 'topic', 0, 'Telescopes');");

  db.exec("DELETE FROM cards_fts;");
  db.exec("DELETE FROM ai_fts;");
  db.exec("INSERT INTO resources_fts(resource_id, project_id, label) "
          "VALUES('res-1', 'proj-1', 'Outdated label');");

  holder::index::Reindexer reindexer(db);
  reindexer.run();

  REQUIRE(count_table(db, "cards_fts") == 1);
  REQUIRE(count_table(db, "ai_fts") == 1);
  REQUIRE(count_table(db, "resources_fts") == 1);
  holder::index::FtsIndexer index(db);
  CHECK(index.search_resources("proj-1", "Outdated", 20, 0).empty());
  const auto hits = index.search_resources("proj-1", "Telescopes", 20, 0);
  REQUIRE(hits.size() == 1);
  CHECK(hits.front().id == "res-1");
}

TEST_CASE("Reindexer throws when cards query prepare fails", "[reindex]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  holder::platform::Db db;
  db.open(db_path);
  apply_schema(db);

  db.exec("DROP TABLE cards;");

  holder::index::Reindexer reindexer(db);
  REQUIRE_THROWS_WITH(
      reindexer.run(),
      Catch::Matchers::ContainsSubstring("prepare reindex cards failed: no such table: cards")
  );
}

TEST_CASE("Reindexer throws when ai messages query prepare fails", "[reindex]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  holder::platform::Db db;
  db.open(db_path);
  apply_schema(db);

  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);");
  db.exec(
      "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, updated_at) "
      "VALUES('card-1', 'proj-1', 'Title', 'cards/aa/bb/card-1.md', 0.0, 1, 1);"
  );
  db.exec("DROP TABLE ai_messages;");

  holder::index::Reindexer reindexer(db);
  REQUIRE_THROWS_WITH(
      reindexer.run(),
      Catch::Matchers::ContainsSubstring(
          "prepare reindex ai messages failed: no such table: ai_messages"
      )
  );
}

TEST_CASE("Reindexer throws when cards scan is interrupted", "[reindex]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  holder::platform::Db db;
  db.open(db_path);
  apply_schema(db);

  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);");

  for (int i = 0; i < 5000; ++i) {
    const std::string id = "card-" + std::to_string(i);
    std::string insert =
        "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, updated_at) "
        "VALUES('";
    insert += id;
    insert += "', 'proj-1', 'Title', 'cards/aa/bb/";
    insert += id;
    insert += ".md', 0.0, 1, 1);";
    db.exec(insert);
  }

  InterruptAfter interrupt{1000};
  sqlite3_progress_handler(db.handle(), 1, sqlite_interrupt_after, &interrupt);
  holder::index::Reindexer reindexer(db);
  REQUIRE_THROWS_WITH(
      reindexer.run(),
      // Which statement is running when the step budget runs out depends on the SQLite build;
      // either way the failure surfaces.
      Catch::Matchers::ContainsSubstring("failed: interrupted")
  );
  sqlite3_progress_handler(db.handle(), 0, nullptr, nullptr);
}

TEST_CASE("Reindexer throws when ai messages scan is interrupted", "[reindex]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  holder::platform::Db db;
  db.open(db_path);
  apply_schema(db);

  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);");
  db.exec("INSERT INTO ai_threads(thread_id, project_id, title, created_at, updated_at) "
          "VALUES('thread-1', 'proj-1', 'Thread', 2, 2);");

  for (int i = 0; i < 5000; ++i) {
    const std::string id = "msg-" + std::to_string(i);
    db.exec(
        "INSERT INTO ai_messages(message_id, thread_id, role, source, content, created_at) "
        "VALUES('" +
        id + "', 'thread-1', 'user', 'manual', 'Hello', 3);"
    );
  }

  InterruptAfter interrupt{5000};
  sqlite3_progress_handler(db.handle(), 1, sqlite_interrupt_after, &interrupt);
  holder::index::Reindexer reindexer(db);
  REQUIRE_THROWS_WITH(
      reindexer.run(),
      // As above: the statement depends on the SQLite build.
      Catch::Matchers::ContainsSubstring("failed: interrupted")
  );
  sqlite3_progress_handler(db.handle(), 0, nullptr, nullptr);
}

TEST_CASE("A reindex that fails keeps the index it would have replaced", "[reindex]") {
  const auto dir = make_temp_dir();
  holder::platform::Db db;
  db.open(dir / "holder.db");
  apply_schema(db);
  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);");
  for (int i = 0; i < 2000; ++i) {
    const std::string id = "card-" + std::to_string(i);
    db.exec(
        "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, updated_at) "
        "VALUES('" +
        id + "', 'proj-1', 'Title', 'cards/aa/bb/" + id + ".md', 0.0, 1, 1);"
    );
  }
  holder::index::Reindexer(db).run();
  REQUIRE(count_table(db, "cards_fts") == 2000);
  // A row for a card that no longer exists, which a finished reindex removes.
  db.exec("INSERT INTO cards_fts(card_id, project_id, title, body) "
          "VALUES('gone', 'proj-1', 'Gone', 'stale');");

  // Count a whole run's steps, then stop a tenth short of the end: inside its write transaction,
  // among the cards it rewrites.
  InterruptAfter counted{1 << 30};
  sqlite3_progress_handler(db.handle(), 1, sqlite_interrupt_after, &counted);
  holder::index::Reindexer(db).run();
  const int steps = (1 << 30) - counted.remaining;
  db.exec("INSERT INTO cards_fts(card_id, project_id, title, body) "
          "VALUES('gone', 'proj-1', 'Gone', 'stale');");
  InterruptAfter interrupt{steps - steps / 10};
  sqlite3_progress_handler(db.handle(), 1, sqlite_interrupt_after, &interrupt);
  CHECK_THROWS(holder::index::Reindexer(db).run());
  sqlite3_progress_handler(db.handle(), 0, nullptr, nullptr);

  // Rolled back as a whole: the stale row survives, and nothing was emptied.
  CHECK(count_table(db, "cards_fts") == 2001);
}

TEST_CASE("A save after a reindex replaces the card's row", "[reindex]") {
  const auto dir = make_temp_dir();
  holder::platform::Db db;
  db.open(dir / "holder.db");
  apply_schema(db);
  db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
          "VALUES('proj-1', 'Project', '/tmp/project', 1, 1);"
          "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, "
          "updated_at) VALUES('card-1', 'proj-1', 'Title', 'cards/aa/bb/card-1.md', 0.0, 1, 1);"
          // Rows under another number, as a rebuilt index has.
          "INSERT INTO cards_fts(rowid, card_id, project_id, title, body) "
          "VALUES(40, 'other', 'proj-1', 'Gone', 'stale');");
  holder::index::Reindexer(db).run();
  REQUIRE(count_table(db, "cards_fts") == 1);

  holder::index::FtsIndexer fts(db);
  fts.upsert_card("card-1", "proj-1", "Title", "Compost", {});
  CHECK(count_table(db, "cards_fts") == 1);
  fts.delete_card("card-1");
  CHECK(count_table(db, "cards_fts") == 0);
}
