#include "index/FtsIndexer.h"
#include "resource/ResourceRepo.h"
#include "resource/ResourceStore.h"
#include "resource/TranslationStore.h"

#include <sqlite3.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace holder::index {
namespace {

void throw_sqlite(sqlite3* db, const std::string& what) {
  const char* msg = db ? sqlite3_errmsg(db) : "unknown sqlite error";
  throw std::runtime_error(what + ": " + msg);
}

void bind_text(sqlite3_stmt* stmt, int idx, const std::string& value) {
  if (sqlite3_bind_text(stmt, idx, value.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_text failed"); // LCOV_EXCL_LINE
  }
}

std::vector<FtsIndexer::TextRange> fts_match_ranges(
    std::string_view marked,
    std::string_view opening_marker,
    std::string_view closing_marker,
    std::string* plain_text = nullptr
) {
  std::vector<FtsIndexer::TextRange> ranges;
  std::optional<std::int32_t> start;
  std::int32_t offset = 0;
  while (!marked.empty()) {
    if (marked.starts_with(opening_marker)) {
      start = offset;
      marked.remove_prefix(opening_marker.size());
    } else if (marked.starts_with(closing_marker)) {
      if (start && *start < offset) ranges.push_back({*start, offset});
      start.reset();
      marked.remove_prefix(closing_marker.size());
    } else {
      if (plain_text) plain_text->push_back(marked.front());
      ++offset;
      marked.remove_prefix(1);
    }
  }
  return ranges;
}

constexpr const char* INSERT_RESOURCE_SEARCH = R"sql(
INSERT INTO resources_fts(resource_id, project_id, label, type, metadata)
SELECT r.resource_id, r.project_id, r.label, r.type,
       COALESCE((SELECT group_concat(value, char(10)) FROM (
         SELECT value FROM resource_metadata
         WHERE resource_id = r.resource_id ORDER BY property, value_index
       )), '')
FROM resources r
WHERE r.type NOT IN ('extraction_suppression', 'translation_suppression')
)sql";

constexpr const char* INSERT_ATTACHMENT_SEARCH = R"sql(
INSERT INTO pdf_pages_fts(resource_id, project_id, metadata, source_resource_id,
                          asset_id, source_hash, page_number)
SELECT r.resource_id, r.project_id, page.value, source.value, asset.value, hash.value,
       page.value_index + 1
FROM resources r
JOIN resource_metadata op ON op.resource_id = r.resource_id
    AND op.property = 'extraction.operation' AND op.value_index = 0
    AND op.value IN ('pdf_embedded_text', 'image_ocr')
JOIN resource_metadata source ON source.resource_id = r.resource_id
    AND source.property = 'extraction.source.resource_id' AND source.value_index = 0
JOIN resource_metadata asset ON asset.resource_id = r.resource_id
    AND asset.property = 'extraction.source.asset_id' AND asset.value_index = 0
JOIN resource_metadata hash ON hash.resource_id = r.resource_id
    AND hash.property = 'extraction.source.plaintext_sha256' AND hash.value_index = 0
JOIN resource_metadata page ON page.resource_id = r.resource_id
    AND page.property = 'extraction.pages'
WHERE r.type = 'extraction' AND page.value <> ''
)sql";

void write_resource_search(sqlite3* db, const char* sql, const std::string& key) {
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &raw, nullptr) != SQLITE_OK)
    throw_sqlite(db, "prepare resource search write failed");
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, sqlite3_finalize);
  bind_text(statement.get(), 1, key);
  if (sqlite3_step(statement.get()) != SQLITE_DONE)
    throw_sqlite(db, "resource search write failed");
}

void insert_translation_pages(holder::platform::Db& db, const std::string& id) {
  const auto translation = holder::resource::ResourceRepo(db).get(id);
  if (!translation) return;
  const auto language = translation->metadata.find("translation.target_language");
  if (language == translation->metadata.end() || language->second.size() != 1 ||
      language->second.front() != "en")
    return;
  const auto source = holder::resource::pdf_translation_attachment(*translation);
  if (!source) return;
  constexpr auto sql = R"sql(
INSERT INTO pdf_pages_fts(resource_id, project_id, metadata, source_resource_id,
                          asset_id, source_hash, page_number)
SELECT page.resource_id, ?, page.value, ?, ?, ?, page.value_index + 1
FROM resource_metadata page
WHERE page.resource_id = ? AND page.property = 'translation.pages' AND page.value <> '';
)sql";
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db.handle(), sql, -1, &raw, nullptr) != SQLITE_OK)
    throw_sqlite(db.handle(), "prepare translated page search write failed");
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, sqlite3_finalize);
  bind_text(statement.get(), 1, translation->project_id);
  bind_text(statement.get(), 2, source->resource_id);
  bind_text(statement.get(), 3, source->asset_id);
  bind_text(statement.get(), 4, source->plaintext_sha256);
  bind_text(statement.get(), 5, id);
  if (sqlite3_step(statement.get()) != SQLITE_DONE)
    throw_sqlite(db.handle(), "translated page search write failed");
}

template <typename ReadRow>
std::vector<FtsIndexer::SearchRow> search_project(
    sqlite3* db,
    const char* sql,
    const char* table,
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset,
    ReadRow read_row
) {
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &raw, nullptr) != SQLITE_OK) {
    throw_sqlite(db, std::string("prepare search ") + table + " failed");
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, sqlite3_finalize);
  bind_text(statement.get(), 1, project_id);
  bind_text(statement.get(), 2, query);
  if (sqlite3_bind_int(statement.get(), 3, limit) != SQLITE_OK ||
      sqlite3_bind_int(statement.get(), 4, offset) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_int failed"); // LCOV_EXCL_LINE
  }

  std::vector<FtsIndexer::SearchRow> rows;
  int status;
  while ((status = sqlite3_step(statement.get())) == SQLITE_ROW) {
    rows.push_back(read_row(statement.get()));
  }
  // Once prepared, a plain SQLITE_ERROR while matching is FTS5 rejecting the query.
  if (status == SQLITE_ERROR)
    throw FtsQueryError(std::string("invalid search query: ") + sqlite3_errmsg(db));
  if (status != SQLITE_DONE) throw_sqlite(db, std::string("search ") + table + " failed");
  return rows;
}

FtsIndexer::SearchRow read_card_match(sqlite3_stmt* stmt) {
  FtsIndexer::SearchRow row;
  row.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
  row.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
  row.updated_at = sqlite3_column_int64(stmt, 2);
  row.created_at = sqlite3_column_int64(stmt, 3);
  row.rank = sqlite3_column_double(stmt, 4);
  const auto* text = sqlite3_column_text(stmt, 5);
  row.snippet = text ? reinterpret_cast<const char*>(text) : "";
  return row;
}

} // namespace

FtsIndexer::FtsIndexer(holder::platform::Db& db)
    : db_(db) {}

namespace {

// Marks [card_id]'s search text changed, so a reindex reading files meanwhile keeps it and term
// statistics recount it, and records the row that holds it now, or none.
void bump_text_revision(
    holder::platform::Db& db,
    const std::string& card_id,
    std::optional<sqlite3_int64> row,
    std::size_t body_start = 0
) {
  static constexpr const char* SQL =
      "INSERT INTO card_text_revisions(card_id, revision, search_row, body_start) "
      "VALUES(?, 1, ?, ?) ON CONFLICT(card_id) DO UPDATE SET revision = revision + 1, "
      "search_row = excluded.search_row, body_start = excluded.body_start;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db.handle(), "prepare card text revision failed");
  }
  bind_text(stmt, 1, card_id);
  if (row) sqlite3_bind_int64(stmt, 2, *row);
  sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(body_start));
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db.handle(), "card text revision failed");
  }
}

// Deletes [card_id]'s row by the rowid recorded for it: finding it by card reads the whole index.
void delete_card_row(holder::platform::Db& db, const std::string& card_id) {
  static constexpr const char* SQL =
      "DELETE FROM cards_fts WHERE card_id = ?1 AND rowid = "
      "(SELECT search_row FROM card_text_revisions WHERE card_id = ?1);";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db.handle(), "prepare delete cards_fts failed");
  }
  bind_text(stmt, 1, card_id);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db.handle(), "delete cards_fts failed");
  }
}

// Makes a card's row change and its revision one change, seen together or not at all, inside a
// caller's transaction or on its own.
class CardChange {
 public:
  explicit CardChange(holder::platform::Db& db)
      : db_(db) {
    db_.exec("SAVEPOINT fts_card;");
  }
  CardChange(const CardChange&) = delete;
  CardChange& operator=(const CardChange&) = delete;
  ~CardChange() {
    if (released_) return;
    try {
      db_.exec("ROLLBACK TO fts_card; RELEASE fts_card;");
    } catch (...) { // LCOV_EXCL_LINE
    }
  }
  void release() {
    db_.exec("RELEASE fts_card;");
    released_ = true;
  }

 private:
  holder::platform::Db& db_;
  bool released_ = false;
};

} // namespace

std::string tags_text(const std::vector<std::string>& tags) {
  std::string text;
  for (const auto& tag : tags)
    text += (text.empty() ? "" : " ") + tag;
  return text;
}

std::string prompt_text(const std::optional<holder::contract::CardPrompt>& prompted) {
  return prompted ? prompted->prompt + "\n\n" : std::string();
}

void FtsIndexer::upsert_card(
    const std::string& card_id,
    const std::string& project_id,
    const std::string& title,
    const std::string& body,
    const std::vector<std::string>& tags,
    const std::optional<holder::contract::CardPrompt>& prompted
) {
  CardChange change(db_);
  static constexpr const char* SQL_INSERT =
      "INSERT INTO cards_fts(card_id, project_id, title, body, tags) "
      "VALUES(?, ?, ?, ?, ?);";

  delete_card_row(db_, card_id);

  sqlite3_stmt* ins = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL_INSERT, -1, &ins, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare insert cards_fts failed");
  }
  bind_text(ins, 1, card_id);
  bind_text(ins, 2, project_id);
  bind_text(ins, 3, title);
  const auto above = prompt_text(prompted);
  bind_text(ins, 4, above + body);
  bind_text(ins, 5, tags_text(tags));
  const int rc_ins = sqlite3_step(ins);
  sqlite3_finalize(ins);
  if (rc_ins != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "insert cards_fts failed"); // LCOV_EXCL_LINE
  }
  bump_text_revision(db_, card_id, sqlite3_last_insert_rowid(db_.handle()), above.size());
  change.release();
}

void FtsIndexer::delete_card(const std::string& card_id) {
  CardChange change(db_);
  delete_card_row(db_, card_id);
  bump_text_revision(db_, card_id, std::nullopt);
  change.release();
}

void FtsIndexer::upsert_message(
    const std::string& message_id,
    const std::string& thread_id,
    const std::string& project_id,
    const std::string& content
) {
  static constexpr const char* SQL_DELETE = "DELETE FROM ai_fts WHERE message_id = ?;";
  static constexpr const char* SQL_INSERT =
      "INSERT INTO ai_fts(message_id, thread_id, project_id, content) "
      "VALUES(?, ?, ?, ?);";

  sqlite3_stmt* del = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL_DELETE, -1, &del, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare delete ai_fts failed");
  }
  bind_text(del, 1, message_id);
  const int rc_del = sqlite3_step(del);
  sqlite3_finalize(del);
  if (rc_del != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "delete ai_fts failed");
  }

  sqlite3_stmt* ins = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL_INSERT, -1, &ins, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare insert ai_fts failed");
  }
  bind_text(ins, 1, message_id);
  bind_text(ins, 2, thread_id);
  bind_text(ins, 3, project_id);
  bind_text(ins, 4, content);
  const int rc_ins = sqlite3_step(ins);
  sqlite3_finalize(ins);
  if (rc_ins != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "insert ai_fts failed"); // LCOV_EXCL_LINE
  }
}

void FtsIndexer::delete_message(const std::string& message_id) {
  static constexpr const char* SQL = "DELETE FROM ai_fts WHERE message_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare delete ai_fts failed");
  }

  bind_text(stmt, 1, message_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "delete ai_fts failed");
  }
}

void FtsIndexer::insert_resource(const std::string& resource_id, const std::string& type) {
  static const std::string sql = std::string(INSERT_RESOURCE_SEARCH) + "AND r.resource_id = ?;";
  static const std::string pages = std::string(INSERT_ATTACHMENT_SEARCH) + "AND r.resource_id = ?;";
  write_resource_search(db_.handle(), sql.c_str(), resource_id);
  write_resource_search(db_.handle(), pages.c_str(), resource_id);
  if (type == holder::resource::translation_resource_type)
    insert_translation_pages(db_, resource_id);
}

void FtsIndexer::delete_resource(const std::string& resource_id) {
  write_resource_search(
      db_.handle(),
      "DELETE FROM resources_fts WHERE resource_id = ?;",
      resource_id
  );
  write_resource_search(
      db_.handle(),
      "DELETE FROM pdf_pages_fts WHERE resource_id = ?;",
      resource_id
  );
}

void FtsIndexer::delete_project_resources(const std::string& project_id) {
  write_resource_search(
      db_.handle(),
      "DELETE FROM resources_fts WHERE project_id = ?;",
      project_id
  );
  write_resource_search(
      db_.handle(),
      "DELETE FROM pdf_pages_fts WHERE project_id = ?;",
      project_id
  );
}

void FtsIndexer::rebuild_resources() {
  db_.exec("DELETE FROM resources_fts;");
  db_.exec("DELETE FROM pdf_pages_fts;");
  db_.exec(INSERT_RESOURCE_SEARCH);
  db_.exec(INSERT_ATTACHMENT_SEARCH);
  for (const auto& id : holder::resource::ResourceRepo(db_).list_ids_of_type(
           holder::resource::translation_resource_type
       ))
    insert_translation_pages(db_, id);
}

std::vector<FtsIndexer::SearchRow> FtsIndexer::search_cards(
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset
) {
  static constexpr const char* SQL = "SELECT c.card_id, c.title, c.updated_at, c.created_at, "
                                     "bm25(cards_fts) AS score, "
                                     // The body, unless only a listed tag matches there.
                                     "CASE WHEN snippet(cards_fts, 3, '[', ']', '...', 10) = "
                                     "snippet(cards_fts, 3, '', '', '...', 10) "
                                     "AND snippet(cards_fts, 4, '[', ']', '...', 10) <> "
                                     "snippet(cards_fts, 4, '', '', '...', 10) "
                                     "THEN snippet(cards_fts, 4, '[', ']', '...', 10) "
                                     "ELSE snippet(cards_fts, 3, '[', ']', '...', 10) END "
                                     "FROM cards_fts "
                                     "JOIN cards c ON c.card_id = cards_fts.card_id "
                                     "WHERE cards_fts.project_id = ? AND cards_fts MATCH ? "
                                     "ORDER BY score "
                                     "LIMIT ? OFFSET ?;";

  return search_project(
      db_.handle(),
      SQL,
      "cards_fts",
      project_id,
      query,
      limit,
      offset,
      read_card_match
  );
}

std::vector<FtsIndexer::SearchRow> FtsIndexer::search_attachment_cards(
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset
) {
  // Materialize FTS functions before ranking. Only live, local attachment links to the
  // indexed bytes qualify, even if an old extraction is still in project history.
  static constexpr auto sql = R"sql(
WITH matches AS MATERIALIZED (
  SELECT c.card_id, c.title, c.updated_at, c.created_at, bm25(pdf_pages_fts) AS score,
         snippet(pdf_pages_fts, 2, '[', ']', '...', 10) AS excerpt, pdf_pages_fts.rowid AS page
  FROM pdf_pages_fts
  JOIN assets a ON a.project_id = pdf_pages_fts.project_id
    AND a.resource_id = pdf_pages_fts.source_resource_id AND a.asset_id = pdf_pages_fts.asset_id
    AND a.plaintext_sha256 = pdf_pages_fts.source_hash
  JOIN card_links l ON l.project_id = a.project_id AND l.to_card_id = a.resource_id
    AND l.to_type = 'resource' AND l.kind = 'attachment'
    AND (l.target_project_id IS NULL OR l.target_project_id = l.project_id)
  JOIN cards c ON c.project_id = l.project_id AND c.card_id = l.from_card_id
  WHERE pdf_pages_fts.project_id = ? AND pdf_pages_fts MATCH ? AND c.deleted_at IS NULL
), ranked AS (
  SELECT *, row_number() OVER (PARTITION BY card_id ORDER BY score, page) AS position FROM matches
)
SELECT card_id, title, updated_at, created_at, score, excerpt FROM ranked
WHERE position = 1 ORDER BY score, card_id LIMIT ? OFFSET ?;
)sql";
  return search_project(
      db_.handle(),
      sql,
      "pdf_pages_fts",
      project_id,
      query,
      limit,
      offset,
      read_card_match
  );
}

std::vector<FtsIndexer::SearchRow> FtsIndexer::search_messages(
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset
) {
  static constexpr const char* SQL = "SELECT m.message_id, m.created_at, "
                                     "bm25(ai_fts) AS score, "
                                     "snippet(ai_fts, 3, '[', ']', '...', 10) "
                                     "FROM ai_fts "
                                     "JOIN ai_messages m ON m.message_id = ai_fts.message_id "
                                     "WHERE ai_fts.project_id = ? AND ai_fts MATCH ? "
                                     "ORDER BY score "
                                     "LIMIT ? OFFSET ?;";

  return search_project(
      db_.handle(),
      SQL,
      "ai_fts",
      project_id,
      query,
      limit,
      offset,
      [](sqlite3_stmt* stmt) {
        SearchRow row;
        row.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        row.created_at = sqlite3_column_int64(stmt, 1);
        row.rank = sqlite3_column_double(stmt, 2);
        const auto* text = sqlite3_column_text(stmt, 3);
        const std::string raw = text ? reinterpret_cast<const char*>(text) : "";
        if (raw.empty()) {
          row.snippet = ""; // LCOV_EXCL_LINE
        } else if (raw.front() == '[' || raw.find('[') != std::string::npos) {
          row.snippet = raw;
        } else {
          row.snippet = "[" + raw + "]"; // LCOV_EXCL_LINE
        }
        return row;
      }
  );
}

std::vector<FtsIndexer::SearchRow> FtsIndexer::search_resources(
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset
) {
  static constexpr const char* SQL = R"sql(
SELECT r.resource_id, r.label, bm25(resources_fts) AS score,
       snippet(resources_fts, -1, '[', ']', '...', 10)
FROM resources_fts
JOIN resources r ON r.resource_id = resources_fts.resource_id
                AND r.project_id = resources_fts.project_id
WHERE resources_fts.project_id = ? AND resources_fts MATCH ?
ORDER BY score, r.resource_id
LIMIT ? OFFSET ?;
)sql";
  return search_project(
      db_.handle(),
      SQL,
      "resources_fts",
      project_id,
      query,
      limit,
      offset,
      [](sqlite3_stmt* stmt) {
        SearchRow row;
        row.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        row.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        row.rank = sqlite3_column_double(stmt, 2);
        const auto* text = sqlite3_column_text(stmt, 3);
        row.snippet = text ? reinterpret_cast<const char*>(text) : "";
        return row;
      }
  );
}

std::vector<FtsIndexer::SearchRow> FtsIndexer::search_pdf_pages(
    const std::string& project_id,
    const std::string& query,
    int limit,
    int offset
) {
  // Rank alternatives before generating excerpts and highlights for the selected pages.
  // Both markers start with a prefix absent from the page. The prefix starts with a
  // byte that occurs nowhere else in either marker, so it cannot straddle a marker boundary.
  static constexpr const char* SQL = R"sql(
WITH RECURSIVE matches AS MATERIALIZED (
  SELECT r.resource_id, r.label, bm25(pdf_pages_fts) AS score,
         a.asset_id, a.original_filename, pdf_pages_fts.page_number,
         COALESCE(pinned.value, document.resource_id) AS extraction_id,
         CASE WHEN document.type = 'holder.translation' THEN document.resource_id END AS translation_id,
         pdf_pages_fts.rowid AS page_row, a.plaintext_sha256 AS attachment_sha256
  FROM pdf_pages_fts
  JOIN resources r ON r.resource_id = pdf_pages_fts.source_resource_id
                  AND r.project_id = pdf_pages_fts.project_id
  JOIN resources document ON document.resource_id = pdf_pages_fts.resource_id
                         AND document.project_id = pdf_pages_fts.project_id
  LEFT JOIN resource_metadata pinned ON pinned.resource_id = document.resource_id
    AND pinned.property = 'translation.source.resource_id' AND pinned.value_index = 0
    AND document.type = 'holder.translation'
  JOIN assets a ON a.asset_id = pdf_pages_fts.asset_id
                AND a.resource_id = r.resource_id AND a.project_id = r.project_id
                AND a.plaintext_sha256 = pdf_pages_fts.source_hash
                AND a.media_type = 'application/pdf'
  WHERE pdf_pages_fts.project_id = ?1 AND pdf_pages_fts MATCH ?2
    AND (document.type <> 'holder.translation' OR pinned.value IS NOT NULL)
), ranked AS (
  SELECT *, row_number() OVER (
    PARTITION BY asset_id, page_number ORDER BY score, translation_id, extraction_id
  ) AS match_position
  FROM matches
), selected AS MATERIALIZED (
  SELECT * FROM ranked
  WHERE match_position = 1
  ORDER BY score, resource_id, asset_id, page_number
  LIMIT ?3 OFFSET ?4
), pages AS MATERIALIZED (
  SELECT selected.page_row, pdf_pages_fts.metadata AS page_text
  FROM selected
  JOIN pdf_pages_fts ON pdf_pages_fts.rowid = selected.page_row
), markers(page_row, marker_number, prefix) AS (
  SELECT page_row, 0, char(1) || '0' || char(3) FROM pages
  UNION ALL
  SELECT markers.page_row, marker_number + 1, char(1) || (marker_number + 1) || char(3)
  FROM markers
  JOIN pages ON pages.page_row = markers.page_row
  WHERE instr(page_text, prefix) > 0
)
SELECT selected.resource_id, selected.label, selected.score,
       snippet(pdf_pages_fts, -1, markers.prefix || 's', markers.prefix || 'e', '...', 10),
       selected.asset_id, selected.original_filename, selected.page_number, selected.extraction_id,
       pages.page_text, selected.translation_id, selected.attachment_sha256,
       highlight(pdf_pages_fts, 2, markers.prefix || 's', markers.prefix || 'e'),
       markers.prefix
FROM selected
JOIN markers ON markers.page_row = selected.page_row
JOIN pages ON pages.page_row = selected.page_row
CROSS JOIN pdf_pages_fts
WHERE pdf_pages_fts.rowid = selected.page_row AND pdf_pages_fts MATCH ?2
  AND instr(pages.page_text, markers.prefix) = 0
ORDER BY selected.score, selected.resource_id, selected.asset_id, selected.page_number;
)sql";
  return search_project(
      db_.handle(),
      SQL,
      "pdf_pages_fts",
      project_id,
      query,
      limit,
      offset,
      [](sqlite3_stmt* stmt) {
        SearchRow row;
        row.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        row.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        row.rank = sqlite3_column_double(stmt, 2);
        const auto* text = sqlite3_column_text(stmt, 3);
        const std::string_view excerpt = text ? reinterpret_cast<const char*>(text) : "";
        row.pdf_page = PdfPage{
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4)),
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5)),
            sqlite3_column_int(stmt, 6),
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7)),
            std::string(
                reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8)),
                static_cast<std::size_t>(sqlite3_column_bytes(stmt, 8))
            ),
            std::nullopt,
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 10)),
            {},
            {}
        };
        if (const auto* id = sqlite3_column_text(stmt, 9))
          row.pdf_page->translation_id = reinterpret_cast<const char*>(id);
        const std::string prefix(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 12)));
        const auto opening_marker = prefix + 's';
        const auto closing_marker = prefix + 'e';
        row.snippet.reserve(excerpt.size());
        row.pdf_page->snippet_ranges =
            fts_match_ranges(excerpt, opening_marker, closing_marker, &row.snippet);
        if (const auto* marked = sqlite3_column_text(stmt, 11)) {
          row.pdf_page->page_match_ranges = fts_match_ranges(
              {reinterpret_cast<const char*>(marked),
               static_cast<std::size_t>(sqlite3_column_bytes(stmt, 11))},
              opening_marker,
              closing_marker
          );
        }
        return row;
      }
  );
}

std::optional<std::string> FtsIndexer::get_body(const std::string& card_id) const {
  static constexpr const char* SQL =
      "SELECT body, (SELECT body_start FROM card_text_revisions WHERE card_id = ?1) "
      "FROM cards_fts WHERE card_id = ?1;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare get body failed");
  }
  bind_text(stmt, 1, card_id);

  std::optional<std::string> out;
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const auto* text = sqlite3_column_text(stmt, 0);
    out = text ? std::string(reinterpret_cast<const char*>(text)) : std::string();
    out->erase(0, static_cast<std::size_t>(sqlite3_column_int64(stmt, 1)));
  } else if (rc != SQLITE_DONE) {
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "get body failed"); // LCOV_EXCL_LINE
  }
  sqlite3_finalize(stmt);
  return out;
}

} // namespace holder::index
