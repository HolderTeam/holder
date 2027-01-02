#include "platform/Migrations.h"
#include "card/CardRepo.h"
#include "identity/IdentityStore.h"
#include "index/FtsIndexer.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "text/Unicode.h"

#include <fstream>
#include <memory>
#include <spdlog/spdlog.h>
#include <sqlite3.h>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace holder::platform {
namespace {

// Named distinctly from Migrations::read_schema_version (below): that public static
// method has the same name and, called unqualified from inside another Migrations member
// function, would resolve to itself via class-scope lookup instead of down to here.
int read_schema_version_impl(Db& db) {
  static constexpr const char* SQL = "SELECT version FROM schema_version LIMIT 1;";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.handle(), SQL, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw std::runtime_error(std::string("sqlite prepare failed: ") + sqlite3_errmsg(db.handle()));
  }

  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const int version = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return version;
  }

  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw std::runtime_error(std::string("sqlite step failed: ") + sqlite3_errmsg(db.handle()));
  }

  throw std::runtime_error("schema_version row missing");
}

void migrate_v1_to_v2(Db& db) {
  static constexpr const char* SQL = R"sql(
CREATE TABLE IF NOT EXISTS card_tags (
  project_id  TEXT NOT NULL,
  card_id     TEXT NOT NULL,
  tag         TEXT NOT NULL,
  created_at  INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id)       ON DELETE CASCADE,

  PRIMARY KEY(project_id, card_id, tag)
);

CREATE INDEX IF NOT EXISTS idx_card_tags_tag
  ON card_tags(project_id, tag);

CREATE INDEX IF NOT EXISTS idx_card_tags_card
  ON card_tags(project_id, card_id);

UPDATE schema_version SET version = 2 WHERE version = 1;
)sql";

  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

void migrate_v2_to_v3(Db& db) {
  static constexpr const char* SQL = R"sql(
DROP TABLE IF EXISTS alerts;

CREATE TABLE IF NOT EXISTS milestones (
  milestone_id  TEXT PRIMARY KEY,
  project_id    TEXT NOT NULL,
  card_id       TEXT NOT NULL,
  start_at      INTEGER NOT NULL,
  end_at        INTEGER NULL,
  all_day       INTEGER NOT NULL DEFAULT 0,
  kind          TEXT NULL,
  description   TEXT NULL,
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id)       ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_milestones_project_card
  ON milestones(project_id, card_id);

CREATE INDEX IF NOT EXISTS idx_milestones_project_start
  ON milestones(project_id, start_at);

UPDATE schema_version SET version = 3 WHERE version = 2;
)sql";

  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

void migrate_v3_to_v4(Db& db) {
  static constexpr const char* SQL = R"sql(
DROP TABLE IF EXISTS asset_placements;
DROP TABLE IF EXISTS assets;
DROP TABLE IF EXISTS resource_metadata;
DROP TABLE IF EXISTS storage_locations;
DROP TABLE IF EXISTS resources;

CREATE TABLE resources (
  resource_id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  type TEXT NOT NULL,
  label TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);
CREATE INDEX idx_resources_project ON resources(project_id);
CREATE INDEX idx_resources_project_type ON resources(project_id, type);

CREATE TABLE resource_metadata (
  resource_id TEXT NOT NULL,
  property TEXT NOT NULL,
  value_index INTEGER NOT NULL,
  value TEXT NOT NULL,
  FOREIGN KEY(resource_id) REFERENCES resources(resource_id) ON DELETE CASCADE,
  PRIMARY KEY(resource_id, property, value_index)
);
CREATE INDEX idx_resource_metadata_property ON resource_metadata(property, value);

CREATE TABLE storage_locations (
  location_id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  name TEXT NOT NULL,
  provider TEXT NOT NULL,
  config_json TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);
CREATE INDEX idx_storage_locations_project ON storage_locations(project_id, updated_at DESC);

CREATE TABLE assets (
  asset_id TEXT PRIMARY KEY,
  resource_id TEXT NOT NULL,
  project_id TEXT NOT NULL,
  original_filename TEXT NOT NULL,
  media_type TEXT NOT NULL,
  byte_size INTEGER NOT NULL,
  plaintext_sha256 TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY(resource_id) REFERENCES resources(resource_id) ON DELETE CASCADE,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  CHECK(byte_size >= 0)
);
CREATE INDEX idx_assets_resource ON assets(resource_id, updated_at DESC);
CREATE INDEX idx_assets_project_hash ON assets(project_id, plaintext_sha256);

CREATE TABLE asset_placements (
  placement_id TEXT PRIMARY KEY,
  asset_id TEXT NOT NULL,
  location_id TEXT NOT NULL,
  object_key TEXT NOT NULL,
  encoding TEXT NOT NULL,
  stored_byte_size INTEGER NOT NULL,
  stored_sha256 TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  FOREIGN KEY(asset_id) REFERENCES assets(asset_id) ON DELETE CASCADE,
  FOREIGN KEY(location_id) REFERENCES storage_locations(location_id) ON DELETE RESTRICT,
  UNIQUE(location_id, object_key),
  CHECK(stored_byte_size >= 0)
);
CREATE INDEX idx_asset_placements_asset ON asset_placements(asset_id);
CREATE INDEX idx_asset_placements_location ON asset_placements(location_id);

UPDATE schema_version SET version = 4 WHERE version = 3;
)sql";

  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

bool table_has_column(Db& db, const char* table, const char* column) {
  sqlite3_stmt* stmt = nullptr;
  const std::string sql = "PRAGMA table_info(" + std::string(table) + ");";
  if (sqlite3_prepare_v2(
          db.handle(),
          sql.c_str(),
          -1,
          &stmt,
          nullptr
      ) != // LCOV_EXCL_START - SQLite prepare failure requires engine fault injection.
      SQLITE_OK) {
    throw std::runtime_error(
        std::string("failed to inspect table schema: ") + sqlite3_errmsg(db.handle())
    );
  } // LCOV_EXCL_STOP

  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
      if (name != nullptr && std::string_view(name) == column) {
        sqlite3_finalize(stmt);
        return true;
      }
      continue;
    }
    sqlite3_finalize(stmt);
    if (rc !=
        SQLITE_DONE) { // LCOV_EXCL_START - SQLite step failure requires engine fault injection.
      throw std::runtime_error(
          std::string("failed to inspect table schema: ") + sqlite3_errmsg(db.handle())
      );
    } // LCOV_EXCL_STOP
    return false;
  }
}

void migrate_v4_to_v5(Db& db) {
  Tx tx(db);
  if (!table_has_column(db, "projects", "id_scheme")) {
    db.exec("ALTER TABLE projects ADD COLUMN id_scheme TEXT NOT NULL DEFAULT 'uuid4' "
            "CHECK(id_scheme IN ('uuid4', 'uuid7'));");
  }
  db.exec("UPDATE schema_version SET version = 5 WHERE version = 4;");
  tx.commit();
}

void migrate_v5_to_v6(Db& db) {
  static constexpr const char* SQL = R"sql(
CREATE INDEX IF NOT EXISTS idx_cards_project_card_id
  ON cards(project_id, card_id);

UPDATE schema_version SET version = 6 WHERE version = 5;
)sql";

  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

// Collection-page indexes (issue 22): card_id tie-breakers for updated order, parent-led
// indexes for roots and children, and card_id in the tag index for tag-filtered pages.
void migrate_v6_to_v7(Db& db) {
  static constexpr const char* SQL = R"sql(
DROP INDEX IF EXISTS idx_cards_project_updated;
CREATE INDEX idx_cards_project_updated
  ON cards(project_id, updated_at, card_id);

CREATE INDEX IF NOT EXISTS idx_cards_project_parent_card_id
  ON cards(project_id, parent_card_id, card_id);

CREATE INDEX IF NOT EXISTS idx_cards_project_parent_updated
  ON cards(project_id, parent_card_id, updated_at, card_id);

DROP INDEX IF EXISTS idx_card_tags_tag;
CREATE INDEX idx_card_tags_tag
  ON card_tags(project_id, tag, card_id);

UPDATE schema_version SET version = 7 WHERE version = 6;
)sql";

  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

void migrate_v7_to_v8(Db& db) {
  static constexpr const char* SQL = R"sql(
CREATE TABLE card_links_v8 (
  project_id TEXT NOT NULL,
  from_card_id TEXT NOT NULL,
  to_card_id TEXT NOT NULL,
  to_type TEXT NOT NULL,
  kind TEXT NOT NULL,
  label TEXT NULL,
  created_at INTEGER NOT NULL,
  target_project_id TEXT NULL,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);

INSERT INTO card_links_v8
  (project_id, from_card_id, to_card_id, to_type, kind, label, created_at, target_project_id)
SELECT project_id, from_card_id, to_card_id, to_type, kind, label, created_at,
       NULL
FROM card_links;

DROP TABLE card_links;
ALTER TABLE card_links_v8 RENAME TO card_links;

CREATE UNIQUE INDEX idx_card_links_identity
  ON card_links(project_id, from_card_id, to_card_id, to_type, kind,
                COALESCE(target_project_id, project_id));
CREATE INDEX idx_card_links_from ON card_links(project_id, from_card_id);
CREATE INDEX idx_card_links_to ON card_links(project_id, to_card_id);
CREATE INDEX idx_card_links_external_target
  ON card_links(target_project_id, to_card_id, to_type, project_id);

CREATE TABLE milestones_v8 (
  milestone_id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  card_id TEXT NOT NULL,
  kind TEXT NULL,
  description TEXT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id) REFERENCES cards(card_id) ON DELETE CASCADE
);
INSERT INTO milestones_v8
  (milestone_id, project_id, card_id, kind, description, created_at, updated_at)
SELECT milestone_id, project_id, card_id, kind, description, created_at, updated_at
FROM milestones;

CREATE TABLE milestone_dates (
  milestone_id TEXT NOT NULL,
  position INTEGER NOT NULL,
  role TEXT NOT NULL CHECK(length(role) > 0),
  date_value TEXT NULL,
  datetime_value TEXT NULL,
  at_epoch INTEGER NULL,
  PRIMARY KEY(milestone_id, position),
  FOREIGN KEY(milestone_id) REFERENCES milestones_v8(milestone_id) ON DELETE CASCADE,
  CHECK ((date_value IS NOT NULL) + (datetime_value IS NOT NULL) = 1),
  CHECK ((date_value IS NOT NULL AND at_epoch IS NULL) OR
         (date_value IS NULL AND at_epoch IS NOT NULL))
);
INSERT INTO milestone_dates
  (milestone_id, position, role, date_value, datetime_value, at_epoch)
SELECT milestone_id, 0, 'start',
       CASE WHEN all_day != 0 THEN strftime('%Y-%m-%d', start_at, 'unixepoch') END,
       CASE WHEN all_day = 0 THEN strftime('%Y-%m-%dT%H:%M:%SZ', start_at, 'unixepoch') END,
       CASE WHEN all_day = 0 THEN start_at END
FROM milestones;
INSERT INTO milestone_dates
  (milestone_id, position, role, date_value, datetime_value, at_epoch)
SELECT milestone_id, 1, 'end',
       CASE WHEN all_day != 0 THEN strftime('%Y-%m-%d', end_at, 'unixepoch') END,
       CASE WHEN all_day = 0 THEN strftime('%Y-%m-%dT%H:%M:%SZ', end_at, 'unixepoch') END,
       CASE WHEN all_day = 0 THEN end_at END
FROM milestones WHERE end_at IS NOT NULL;

DROP INDEX idx_milestones_project_card;
DROP INDEX idx_milestones_project_start;
DROP TABLE milestones;
ALTER TABLE milestones_v8 RENAME TO milestones;
CREATE INDEX idx_milestones_project_card ON milestones(project_id, card_id);
CREATE INDEX idx_milestone_dates_day ON milestone_dates(role, date_value, milestone_id);
CREATE INDEX idx_milestone_dates_instant ON milestone_dates(role, at_epoch, milestone_id);
UPDATE schema_version SET version = 8 WHERE version = 7;
)sql";
  Tx tx(db);
  db.exec(SQL);
  tx.commit();
}

void migrate_resource_search_to_v11(Db& db) {
  Tx tx(db);
  db.exec(R"sql(
DROP TABLE IF EXISTS resources_fts;
CREATE VIRTUAL TABLE resources_fts USING fts5(
  resource_id UNINDEXED,
  project_id  UNINDEXED,
  label,
  type,
  metadata,
  tokenize = 'unicode61'
);
CREATE VIRTUAL TABLE IF NOT EXISTS pdf_pages_fts USING fts5(
  resource_id UNINDEXED,
  project_id UNINDEXED,
  metadata,
  source_resource_id UNINDEXED,
  asset_id UNINDEXED,
  source_hash UNINDEXED,
  page_number UNINDEXED,
  tokenize = 'unicode61'
);
)sql");
  holder::index::FtsIndexer(db).rebuild_resources();
  db.exec("UPDATE schema_version SET version = 11 WHERE version IN (8, 9, 10);");
  tx.commit();
}

void migrate_v11_to_v12(Db& db) {
  Tx tx(db);
  db.exec(R"sql(
DROP INDEX IF EXISTS idx_cards_project_parent_sort;
CREATE INDEX idx_cards_project_parent_sort
  ON cards(project_id, parent_card_id, sort_key, card_id);
UPDATE schema_version SET version = 12 WHERE version = 11;
)sql");
  tx.commit();
}

void migrate_v12_to_v13(Db& db) {
  Tx tx(db);
  db.exec(R"sql(
CREATE INDEX IF NOT EXISTS idx_cards_project_created
  ON cards(project_id, created_at, card_id);
UPDATE schema_version SET version = 13 WHERE version = 12;
)sql");
  tx.commit();
}

void migrate_v13_to_v14(Db& db) {
  Tx tx(db);
  if (!table_has_column(db, "cards", "title_key"))
    db.exec("ALTER TABLE cards ADD COLUMN title_key TEXT NOT NULL DEFAULT '';");
  // Every existing title's key, from the same folding new writes use.
  sqlite3_stmt* select = nullptr;
  sqlite3_stmt* update = nullptr;
  if (sqlite3_prepare_v2(db.handle(), "SELECT card_id, title FROM cards;", -1, &select, nullptr) !=
          SQLITE_OK ||
      sqlite3_prepare_v2(
          db.handle(),
          "UPDATE cards SET title_key = ? WHERE card_id = ?;",
          -1,
          &update,
          nullptr
      ) != SQLITE_OK) {
    sqlite3_finalize(select); // LCOV_EXCL_LINE
    sqlite3_finalize(update); // LCOV_EXCL_LINE
    throw std::runtime_error("prepare title key backfill failed"); // LCOV_EXCL_LINE
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> select_owner(
      select,
      sqlite3_finalize
  );
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> update_owner(
      update,
      sqlite3_finalize
  );
  while (sqlite3_step(select) == SQLITE_ROW) {
    const auto* id = reinterpret_cast<const char*>(sqlite3_column_text(select, 0));
    const auto* title = reinterpret_cast<const char*>(sqlite3_column_text(select, 1));
    const auto key = holder::card::title_key(title ? title : "");
    sqlite3_bind_text(update, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(update, 2, id, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(update) != SQLITE_DONE)
      throw std::runtime_error("title key backfill failed"); // LCOV_EXCL_LINE
    sqlite3_reset(update);
  }
  db.exec(R"sql(
CREATE INDEX IF NOT EXISTS idx_cards_project_title_key
  ON cards(project_id, title_key, card_id);
UPDATE schema_version SET version = 14 WHERE version = 13;
)sql");
  tx.commit();
}

void migrate_v16_to_v17(Db& db) {
  // Card text revisions: empty until cards' search text next changes.
  Tx tx(db);
  db.exec(R"SQL(
CREATE TABLE IF NOT EXISTS card_text_revisions (
  card_id  TEXT PRIMARY KEY,
  revision INTEGER NOT NULL
) WITHOUT ROWID;
UPDATE schema_version SET version = 17 WHERE version = 16;
)SQL");
  tx.commit();
}

void migrate_v17_to_v18(Db& db) {
  // Term statistics: derived tables, empty until a set is first asked for.
  Tx tx(db);
  db.exec(R"SQL(
CREATE TABLE IF NOT EXISTS term_sets (
  set_id          INTEGER PRIMARY KEY AUTOINCREMENT, -- Never reused: a lookup holds it.
  project_id      TEXT NOT NULL,
  segmenter       TEXT NOT NULL,
  language        TEXT NOT NULL,
  version         INTEGER NOT NULL,
  unicode_version TEXT NOT NULL,
  card_count      INTEGER NOT NULL DEFAULT 0,
  term_count      INTEGER NOT NULL DEFAULT 0,
  occurrences     INTEGER NOT NULL DEFAULT 0,
  used            INTEGER NOT NULL,
  UNIQUE(project_id, segmenter, language, version, unicode_version),
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS term_set_cards (
  set_id   INTEGER NOT NULL,
  card_id  TEXT NOT NULL,
  revision INTEGER NOT NULL,
  terms    INTEGER NOT NULL, -- Its rows in term_card_counts, so saves can be sized.
  PRIMARY KEY(set_id, card_id),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS term_card_counts (
  set_id      INTEGER NOT NULL,
  card_id     TEXT NOT NULL,
  term        TEXT NOT NULL,
  occurrences INTEGER NOT NULL,
  PRIMARY KEY(set_id, card_id, term),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS term_totals (
  set_id      INTEGER NOT NULL,
  term        TEXT NOT NULL,
  cards       INTEGER NOT NULL,
  occurrences INTEGER NOT NULL,
  PRIMARY KEY(set_id, term),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;
UPDATE schema_version SET version = 18 WHERE version = 17;
)SQL");
  tx.commit();
}

void migrate_v18_to_v19(Db& db) {
  // Search finds the tags listed in card front matter. No card has any before this version.
  Tx tx(db);
  db.exec(R"SQL(
CREATE VIRTUAL TABLE new_cards_fts USING fts5(
  card_id    UNINDEXED,
  project_id UNINDEXED,
  title,
  body,
  tags,
  tokenize = 'unicode61'
);
INSERT INTO new_cards_fts(rowid, card_id, project_id, title, body, tags)
SELECT rowid, card_id, project_id, title, body, '' FROM cards_fts;
DROP TABLE cards_fts;
ALTER TABLE new_cards_fts RENAME TO cards_fts;
UPDATE schema_version SET version = 19 WHERE version = 18;
)SQL");
  tx.commit();
}

void migrate_v19_to_v20(Db& db) {
  // Each card's row in the search index. A card without a revision starts at 0, as unchanged.
  Tx tx(db);
  if (!table_has_column(db, "card_text_revisions", "search_row"))
    db.exec("ALTER TABLE card_text_revisions ADD COLUMN search_row INTEGER;");
  db.exec(R"SQL(
INSERT INTO card_text_revisions(card_id, revision, search_row)
SELECT card_id, 0, max(rowid) FROM cards_fts WHERE card_id IS NOT NULL GROUP BY card_id
ON CONFLICT(card_id) DO UPDATE SET search_row = excluded.search_row;
UPDATE schema_version SET version = 20 WHERE version = 19;
)SQL");
  tx.commit();
}

void migrate_v20_to_v21(Db& db) {
  Tx tx(db);
  db.exec(R"SQL(
CREATE TABLE IF NOT EXISTS identities (
  project_id   TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
  identity_id  TEXT NOT NULL,
  record_json  TEXT NOT NULL,
  PRIMARY KEY(project_id, identity_id)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS claims (
  project_id    TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
  claim_id      TEXT NOT NULL,
  subject_type  TEXT NOT NULL,
  subject_id    TEXT NOT NULL,
  property      TEXT NOT NULL,
  target_type   TEXT,
  target_id     TEXT,
  name_key      TEXT,
  record_json   TEXT NOT NULL,
  PRIMARY KEY(project_id, claim_id)
) WITHOUT ROWID;

CREATE INDEX IF NOT EXISTS idx_claims_subject
  ON claims(project_id, subject_type, subject_id, property);
CREATE INDEX IF NOT EXISTS idx_claims_target
  ON claims(project_id, target_type, target_id, property) WHERE target_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS idx_claims_name
  ON claims(project_id, name_key, subject_id) WHERE name_key IS NOT NULL;
UPDATE schema_version SET version = 21 WHERE version = 20;
)SQL");
  tx.commit();
}

// v21 has folded names, v22 added a derived word index and v23 added card types.
// Build the v24 index once from the folded names, even for locked projects.
void migrate_to_v24(Db& db) {
  Tx tx(db);
  // Keep existing v23 card data. Opening the database fills in missing card types.
  if (!table_has_column(db, "cards", "card_type"))
    db.exec("ALTER TABLE cards ADD COLUMN card_type TEXT NULL;");
  if (!table_has_column(db, "card_text_revisions", "body_start"))
    db.exec("ALTER TABLE card_text_revisions ADD COLUMN body_start INTEGER NOT NULL DEFAULT 0;");

  db.exec(R"SQL(
DROP TABLE IF EXISTS claim_name_words;
CREATE TABLE claim_name_words (
  project_id TEXT NOT NULL,
  claim_id   TEXT NOT NULL,
  start_byte INTEGER NOT NULL,
  search_byte INTEGER NOT NULL,
  word_key   TEXT NOT NULL,
  PRIMARY KEY(project_id, claim_id, start_byte),
  FOREIGN KEY(project_id, claim_id) REFERENCES claims(project_id, claim_id) ON DELETE CASCADE
) WITHOUT ROWID;
CREATE INDEX idx_claim_name_words_prefix
  ON claim_name_words(project_id, word_key);
)SQL");
  identity::backfill_name_words(db);
  db.exec("UPDATE schema_version SET version = 24 WHERE version IN (21,22,23);");
  tx.commit();
}

void migrate_v24_to_v25(Db& db) {
  Tx tx(db);
  db.exec(R"SQL(
CREATE TABLE IF NOT EXISTS milestone_people (
  milestone_id TEXT NOT NULL,
  position     INTEGER NOT NULL,
  identity_id  TEXT NOT NULL,
  role         TEXT NOT NULL CHECK(role IN ('participant', 'responsible', 'promised_to')),
  PRIMARY KEY(milestone_id, position),
  UNIQUE(milestone_id, identity_id, role),
  FOREIGN KEY(milestone_id) REFERENCES milestones(milestone_id) ON DELETE CASCADE
);
CREATE INDEX IF NOT EXISTS idx_milestone_people_identity
  ON milestone_people(identity_id, role, milestone_id);
UPDATE schema_version SET version = 25 WHERE version = 24;
)SQL");
  tx.commit();
}

void migrate_v25_to_v26(Db& db) {
  Tx tx(db);
  if (!table_has_column(db, "milestones", "outcome"))
    db.exec(R"SQL(
ALTER TABLE milestones ADD COLUMN outcome TEXT NOT NULL DEFAULT 'outstanding'
    CHECK(outcome IN ('outstanding', 'completed', 'cancelled', 'skipped'));
)SQL");
  db.exec(R"SQL(
CREATE INDEX IF NOT EXISTS idx_milestones_resolved
  ON milestones(project_id, card_id) WHERE outcome <> 'outstanding';
UPDATE schema_version SET version = 26 WHERE version = 25;
)SQL");
  tx.commit();
}

void migrate_v26_to_v27(Db& db) {
  Tx tx(db);
  db.exec(R"SQL(
CREATE INDEX IF NOT EXISTS idx_claims_git_author
  ON claims(project_id, json_extract(record_json, '$.value.text'), claim_id)
  WHERE subject_type = 'identity' AND property = 'git_author';
CREATE INDEX IF NOT EXISTS idx_claims_git_listing
  ON claims(project_id, claim_id)
  WHERE subject_type = 'identity' AND property = 'git_author';
UPDATE schema_version SET version = 27 WHERE version = 26;
)SQL");
  tx.commit();
}

// Conversations are cards now. What this device kept about runs in the old ones is dropped.
void migrate_v27_to_v28(Db& db) {
  Tx tx(db);
  db.exec(R"SQL(
DROP TABLE IF EXISTS ai_runs;
DROP TABLE IF EXISTS ai_thread_compaction_state;
CREATE TABLE IF NOT EXISTS ai_runs (
  run_id       TEXT PRIMARY KEY,
  project_id   TEXT NULL,
  thread_id    TEXT NULL,
  message_id   TEXT NULL,
  mode         TEXT NOT NULL,
  prompt       TEXT NOT NULL,
  context_json TEXT NULL,
  router_model TEXT NULL,
  ranked_json  TEXT NULL,
  policy_trace_json TEXT NULL,
  chosen_model TEXT NULL,
  status       TEXT NOT NULL,
  error        TEXT NULL,
  created_at   INTEGER NOT NULL,
  updated_at   INTEGER NOT NULL,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE SET NULL,
  FOREIGN KEY(thread_id)  REFERENCES cards(card_id) ON DELETE SET NULL,
  FOREIGN KEY(message_id) REFERENCES cards(card_id) ON DELETE SET NULL
);
CREATE INDEX IF NOT EXISTS idx_ai_runs_project_time ON ai_runs(project_id, created_at);
CREATE INDEX IF NOT EXISTS idx_ai_runs_thread_time ON ai_runs(thread_id, created_at);
CREATE TABLE IF NOT EXISTS ai_thread_compaction_state (
  thread_id                  TEXT PRIMARY KEY,
  rolling_summary            TEXT NULL,
  pinned_facts_json          TEXT NULL,
  last_compacted_message_id  TEXT NULL,
  updated_at                 INTEGER NOT NULL,
  FOREIGN KEY(thread_id) REFERENCES cards(card_id) ON DELETE CASCADE
);
UPDATE schema_version SET version = 28 WHERE version = 27;
)SQL");
  tx.commit();
}

} // namespace

std::string Migrations::read_file(const std::filesystem::path& p) {
  std::ifstream in(p);
  if (!in.is_open()) {
    throw std::runtime_error("Failed to open schema file: " + path_to_utf8(p));
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool Migrations::has_any_tables(Db& db) {
  // Check for any non-internal tables.
  static constexpr const char* SQL = "SELECT 1 "
                                     "FROM sqlite_master "
                                     "WHERE type='table' "
                                     "  AND name NOT LIKE 'sqlite_%' "
                                     "LIMIT 1;";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.handle(), SQL, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw std::runtime_error(std::string("sqlite prepare failed: ") + sqlite3_errmsg(db.handle()));
  }

  rc = sqlite3_step(stmt);
  bool any = (rc == SQLITE_ROW);

  sqlite3_finalize(stmt);
  return any;
}

void Migrations::ensure_schema(Db& db, const std::filesystem::path& schema_sql_path) {
  spdlog::info("DB opened: {}", path_to_utf8(db.path()));

  if (has_any_tables(db)) {
    spdlog::info("Schema already present (tables exist), skipping schema apply.");
    return;
  }

  spdlog::info("No tables found; applying schema from: {}", path_to_utf8(schema_sql_path));
  const auto sql = read_file(schema_sql_path);

  Tx tx(db);
  db.exec(sql);
  tx.commit();

  spdlog::info("Schema applied successfully.");
}

bool Migrations::migrate_to_latest(Db& db) {
  int version = read_schema_version_impl(db);
  if (version > latest_schema_version) {
    throw std::runtime_error(
        "Schema version mismatch. Expected at most " + std::to_string(latest_schema_version) +
        ", got " + std::to_string(version)
    );
  }

  bool migrated = false;
  while (version < latest_schema_version) {
    switch (version) {
    case 1:
      migrate_v1_to_v2(db);
      version = 2;
      migrated = true;
      break;
    case 2:
      migrate_v2_to_v3(db);
      version = 3;
      migrated = true;
      break;
    case 3:
      migrate_v3_to_v4(db);
      version = 4;
      migrated = true;
      break;
    case 4:
      migrate_v4_to_v5(db);
      version = 5;
      migrated = true;
      break;
    case 5:
      migrate_v5_to_v6(db);
      version = 6;
      migrated = true;
      break;
    case 6:
      migrate_v6_to_v7(db);
      version = 7;
      migrated = true;
      break;
    case 7:
      migrate_v7_to_v8(db);
      version = 8;
      migrated = true;
      break;
    case 8:
    case 9:
    case 10:
      migrate_resource_search_to_v11(db);
      version = 11;
      migrated = true;
      break;
    case 11:
      migrate_v11_to_v12(db);
      version = 12;
      migrated = true;
      break;
    case 12:
      migrate_v12_to_v13(db);
      version = 13;
      migrated = true;
      break;
    case 13:
      migrate_v13_to_v14(db);
      version = 14;
      migrated = true;
      break;
    case 14:
    case 15: {
      // Include image extractions in the page index alongside PDFs.
      Tx tx(db);
      holder::index::FtsIndexer(db).rebuild_resources();
      db.exec("UPDATE schema_version SET version = 16 WHERE version IN (14, 15);");
      tx.commit();
      version = 16;
      migrated = true;
      break;
    }
    case 16:
      migrate_v16_to_v17(db);
      version = 17;
      migrated = true;
      break;
    case 17:
      migrate_v17_to_v18(db);
      version = 18;
      migrated = true;
      break;
    case 18:
      migrate_v18_to_v19(db);
      version = 19;
      migrated = true;
      break;
    case 19:
      migrate_v19_to_v20(db);
      version = 20;
      migrated = true;
      break;
    case 20:
      migrate_v20_to_v21(db);
      version = 21;
      migrated = true;
      break;
    case 21:
    case 22:
    case 23:
      migrate_to_v24(db);
      version = 24;
      migrated = true;
      break;
    case 24:
      migrate_v24_to_v25(db);
      version = 25;
      migrated = true;
      break;
    case 25:
      migrate_v25_to_v26(db);
      version = 26;
      migrated = true;
      break;
    case 26:
      migrate_v26_to_v27(db);
      version = 27;
      migrated = true;
      break;
    case 27:
      migrate_v27_to_v28(db);
      version = 28;
      migrated = true;
      break;
    default:
      throw std::runtime_error("Unsupported schema version: " + std::to_string(version));
    }
  }
  return migrated;
}

void Migrations::ensure_schema_version(Db& db, int expected_version) {
  const int version = read_schema_version_impl(db);
  if (version != expected_version) {
    throw std::runtime_error(
        "Schema version mismatch. Expected " + std::to_string(expected_version) + ", got " +
        std::to_string(version)
    );
  }
}

int Migrations::read_schema_version(Db& db) { return read_schema_version_impl(db); }

} // namespace holder::platform
