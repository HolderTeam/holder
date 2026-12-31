#include "card/CardRepo.h"
#include "card/CardTypes.h"
#include "card/TagExtractor.h"
#include "text/Unicode.h"

#include <sqlite3.h>

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <utility>

namespace holder::card {
namespace {

// The condition for the types the main views show. The names are the contract's own.
std::string listed_types(const std::string& column) {
  std::string named;
  bool plain = false;
  for (const auto& type : kCardTypes) {
    if ((type.traits & trait_bit(CardTrait::Listed)) == 0) continue;
    if (type.name.empty())
      plain = true;
    else
      named += (named.empty() ? "'" : ", '") + std::string(type.name) + "'";
  }
  std::string out = plain ? column + " IS NULL" : "";
  if (!named.empty()) out += (plain ? " OR " : "") + column + " IN (" + named + ")";
  return "(" + out + ")";
}

void throw_sqlite(sqlite3* db, const std::string& what) {
  const char* msg = db ? sqlite3_errmsg(db) : "unknown sqlite error";
  throw std::runtime_error(what + ": " + msg);
}

[[noreturn]] void throw_card_step_error(sqlite3_stmt* stmt, const char* operation, int rc) {
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  auto* db = sqlite3_db_handle(stmt);
  const int extended = sqlite3_extended_errcode(db);
  const std::string message = sqlite3_errmsg(db);
  if (holder::platform::sqlite_trace_enabled()) {
    std::fprintf(
        stderr,
        "Holder SQLite db=%" PRIxPTR " stmt=%p %s: step=%d primary=%d extended=%d: %s\n",
        reinterpret_cast<std::uintptr_t>(db),
        static_cast<void*>(stmt),
        operation,
        rc,
        rc & 0xff,
        extended,
        message.c_str()
    );
  }
  throw std::runtime_error(std::string(operation) + ": " + message);
}

void bind_text(sqlite3_stmt* stmt, int idx, const std::string& value) {
  if (sqlite3_bind_text(stmt, idx, value.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_text failed"); // LCOV_EXCL_LINE
  }
}

void bind_text_optional(sqlite3_stmt* stmt, int idx, const std::optional<std::string>& value) {
  if (value.has_value()) {
    bind_text(stmt, idx, value.value());
  } else if (sqlite3_bind_null(stmt, idx) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_null failed"); // LCOV_EXCL_LINE
  }
}

void bind_int64(sqlite3_stmt* stmt, int idx, long long value) {
  if (sqlite3_bind_int64(stmt, idx, static_cast<sqlite3_int64>(value)) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_int64 failed"); // LCOV_EXCL_LINE
  }
}

void bind_int64_optional(sqlite3_stmt* stmt, int idx, const std::optional<long long>& value) {
  if (value.has_value()) {
    bind_int64(stmt, idx, value.value());
  } else if (sqlite3_bind_null(stmt, idx) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_null failed"); // LCOV_EXCL_LINE
  }
}

void bind_double(sqlite3_stmt* stmt, int idx, double value) {
  if (sqlite3_bind_double(stmt, idx, value) != SQLITE_OK) {
    throw std::runtime_error("sqlite bind_double failed"); // LCOV_EXCL_LINE
  }
}

holder::model::Card read_card(sqlite3_stmt* stmt) {
  holder::model::Card c;
  c.card_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
  c.project_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
  c.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
  c.rel_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));

  if (sqlite3_column_type(stmt, 4) == SQLITE_NULL) {
    c.parent_card_id.reset();
  } else {
    c.parent_card_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
  }

  c.sort_key = sqlite3_column_double(stmt, 5);
  c.created_at = sqlite3_column_int64(stmt, 6);
  c.updated_at = sqlite3_column_int64(stmt, 7);

  if (sqlite3_column_type(stmt, 8) == SQLITE_NULL) {
    c.deleted_at.reset();
  } else {
    c.deleted_at = sqlite3_column_int64(stmt, 8);
  }

  if (sqlite3_column_type(stmt, 9) != SQLITE_NULL)
    c.card_type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));

  return c;
} // LCOV_EXCL_LINE

std::string deletion_scope_clause(holder::model::CardScope scope) {
  switch (scope) {
  case holder::model::CardScope::Live:
    return " AND deleted_at IS NULL";
  case holder::model::CardScope::Trashed:
    return " AND deleted_at IS NOT NULL";
  case holder::model::CardScope::Either:
    return {};
  }
  throw std::invalid_argument("invalid card scope"); // LCOV_EXCL_LINE
}

} // namespace

std::string title_key(std::string_view title) {
  return holder::text::utf8_prefix(holder::text::caseless_key(title), kTitleKeyBytes);
}

CardPageCursor page_cursor_after(const holder::model::Card& last) {
  return {
      last.card_id,
      last.updated_at,
      last.sort_key,
      last.created_at,
      title_key(last.title),
  };
}

CardRepo::CardRepo(holder::platform::Db& db)
    : db_(db) {}

void CardRepo::create(const holder::model::Card& card) {
  static constexpr const char* SQL =
      "INSERT INTO cards(card_id, project_id, title, rel_path, parent_card_id, "
      "sort_key, created_at, updated_at, deleted_at, title_key, card_type) "
      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare insert card failed");
  }

  bind_text(stmt, 1, card.card_id);
  bind_text(stmt, 2, card.project_id);
  bind_text(stmt, 3, card.title);
  bind_text(stmt, 4, card.rel_path);
  bind_text_optional(stmt, 5, card.parent_card_id);
  bind_double(stmt, 6, card.sort_key);
  bind_int64(stmt, 7, card.created_at);
  bind_int64(stmt, 8, card.updated_at);
  bind_int64_optional(stmt, 9, card.deleted_at);
  const auto key = title_key(card.title);
  bind_text(stmt, 10, key);
  bind_text_optional(stmt, 11, card.card_type);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "insert card failed");
  }
}

std::optional<holder::model::Card> CardRepo::get(const std::string& card_id) const {
  static constexpr const char* SQL =
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
      "created_at, updated_at, deleted_at, card_type "
      "FROM cards WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare get card failed");
  }

  bind_text(stmt, 1, card_id);

  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    auto card = read_card(stmt);
    sqlite3_finalize(stmt);
    return card;
  }

  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "get card failed");
  }
  return std::nullopt;
}

std::optional<holder::model::Card> CardRepo::find_by_id(
    const std::string& project_id,
    const std::string& card_id,
    holder::model::CardScope scope
) const {
  const std::string sql = "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
                          "created_at, updated_at, deleted_at, card_type "
                          "FROM cards WHERE project_id = ? AND card_id = ?" +
                          deletion_scope_clause(scope) + ";";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare find card by id failed");
  }

  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, card_id);

  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    auto card = read_card(stmt);
    sqlite3_finalize(stmt);
    return card;
  }

  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "find card by id failed"); // LCOV_EXCL_LINE
  }
  return std::nullopt;
}

std::vector<holder::model::Card> CardRepo::find_by_id_prefix(
    const std::string& project_id,
    const std::string& prefix,
    holder::model::CardScope scope,
    int limit,
    int offset
) const {
  if (limit <= 0) return {};

  // Canonical card IDs contain only hexadecimal digits and hyphens. The range keeps
  // SQLite on the project/card ID index; substr preserves literal starts-with
  // semantics even if a non-canonical value exists in an older database.
  const std::string sql =
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
      "created_at, updated_at, deleted_at, card_type "
      "FROM cards WHERE project_id = ? AND card_id >= ? AND card_id < (? || '~') "
      "AND substr(card_id, 1, length(?)) = ?" +
      deletion_scope_clause(scope) + " ORDER BY card_id ASC LIMIT ? OFFSET ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare find cards by id prefix failed");
  }

  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, prefix);
  bind_text(stmt, 3, prefix);
  bind_text(stmt, 4, prefix);
  bind_text(stmt, 5, prefix);
  sqlite3_bind_int(stmt, 6, limit);
  sqlite3_bind_int(stmt, 7, offset);

  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      out.push_back(read_card(stmt));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "find cards by id prefix failed"); // LCOV_EXCL_LINE
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  return out;
}

std::vector<holder::model::Card> CardRepo::find_by_title_ignoring_case(
    const std::string& project_id,
    const std::string& title,
    holder::model::CardScope scope,
    int limit,
    int offset
) const {
  if (limit <= 0) return {};
  const std::string sql = "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
                          "created_at, updated_at, deleted_at, card_type "
                          "FROM cards WHERE project_id = ? AND title_key = ?" +
                          deletion_scope_clause(scope) + " ORDER BY card_id;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(
        db_.handle(),
        "prepare find cards by title ignoring case failed"
    ); // LCOV_EXCL_LINE
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  const auto wanted = holder::text::caseless_key(title);
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, holder::text::utf8_prefix(wanted, kTitleKeyBytes));
  std::vector<holder::model::Card> out;
  // The stored key is a prefix, so a long title's candidates are checked in full.
  while (std::cmp_less(out.size(), limit)) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) {
      throw_sqlite(db_.handle(), "find cards by title ignoring case failed"); // LCOV_EXCL_LINE
    }
    auto card = read_card(stmt);
    if (holder::text::caseless_key(card.title) == wanted) {
      if (offset > 0) {
        --offset;
      } else {
        out.push_back(std::move(card));
      }
    }
  }
  return out;
}

std::vector<holder::model::Card> CardRepo::find_by_exact_title(
    const std::string& project_id,
    const std::string& title,
    holder::model::CardScope scope,
    int limit,
    int offset
) const {
  if (limit <= 0) return {};

  const std::string sql = "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
                          "created_at, updated_at, deleted_at, card_type "
                          "FROM cards WHERE project_id = ? AND title = ?" +
                          deletion_scope_clause(scope) + " ORDER BY card_id LIMIT ? OFFSET ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare find cards by exact title failed");
  }

  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, title);
  sqlite3_bind_int(stmt, 3, limit);
  sqlite3_bind_int(stmt, 4, offset);

  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      out.push_back(read_card(stmt));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "find cards by exact title failed"); // LCOV_EXCL_LINE
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  return out;
}

std::vector<holder::model::Card> CardRepo::list_roots(const std::string& project_id) const {
  static constexpr const char* SQL =
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
      "created_at, updated_at, deleted_at, card_type "
      "FROM cards WHERE project_id = ? AND parent_card_id IS NULL "
      "ORDER BY sort_key ASC, card_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare list cards failed");
  }
  bind_text(stmt, 1, project_id);

  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      out.push_back(read_card(stmt));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "list cards failed"); // LCOV_EXCL_LINE
  }

  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  return out;
} // LCOV_EXCL_LINE

std::vector<holder::model::Card> CardRepo::list_children(
    const std::string& project_id,
    const std::string& parent_card_id
) const {
  static constexpr const char* SQL =
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
      "created_at, updated_at, deleted_at, card_type "
      "FROM cards WHERE project_id = ? AND parent_card_id = ? "
      "ORDER BY sort_key ASC, card_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare list child cards failed");
  }
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, parent_card_id);

  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      out.push_back(read_card(stmt));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "list child cards failed"); // LCOV_EXCL_LINE
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  return out;
} // LCOV_EXCL_LINE

std::vector<holder::model::Card> CardRepo::list_all(const std::string& project_id) const {
  static constexpr const char* SQL =
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
      "created_at, updated_at, deleted_at, card_type "
      "FROM cards WHERE project_id = ? "
      "ORDER BY sort_key ASC, card_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare list all cards failed");
  }
  bind_text(stmt, 1, project_id);

  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      out.push_back(read_card(stmt));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    throw_card_step_error(stmt, "list all cards failed", rc); // LCOV_EXCL_LINE
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  return out;
} // LCOV_EXCL_LINE

std::vector<holder::model::Card> CardRepo::list_collection_page(
    const std::string& project_id,
    const CardPageQuery& query,
    int limit
) const {
  if (limit <= 0) throw std::invalid_argument("limit must be positive");
  switch (query.order) {
  case CardPageOrder::CardIdAsc:
  case CardPageOrder::UpdatedDesc:
  case CardPageOrder::SortKeyAsc:
  case CardPageOrder::CreatedDesc:
  case CardPageOrder::TitleAsc:
    break;
  default:
    throw std::invalid_argument("unsupported card page order");
  }
  const auto* children = std::get_if<CardPageChildrenOf>(&query.parent);
  if (children && children->card_id.empty())
    throw std::invalid_argument("children parent card_id must not be empty");
  if (query.cursor.has_value() && query.cursor->card_id.empty())
    throw std::invalid_argument("cursor card_id must not be empty");
  if (query.cursor.has_value() && query.order == CardPageOrder::UpdatedDesc &&
      !query.cursor->updated_at.has_value())
    throw std::invalid_argument("updated-order cursor must include updated_at");
  if (query.cursor.has_value() && query.order == CardPageOrder::SortKeyAsc &&
      !query.cursor->sort_key.has_value())
    throw std::invalid_argument("sort-order cursor must include sort_key");
  if (query.cursor.has_value() && query.order == CardPageOrder::CreatedDesc &&
      !query.cursor->created_at.has_value())
    throw std::invalid_argument("created-order cursor must include created_at");
  if (query.cursor.has_value() && query.order == CardPageOrder::TitleAsc &&
      !query.cursor->title_key.has_value())
    throw std::invalid_argument("title-order cursor must include title_key");
  if (query.tag.has_value() && !holder::core::is_valid_tag(*query.tag))
    throw std::invalid_argument("Invalid tag.");
  // A tag filter starts from the tag's index entries, so a page costs the same whether the tag
  // is on a few cards or most of them; card_id order then comes from that index directly. The
  // card_id column named in card_id order must be the one from the table SQLite walks.
  const bool tagged = query.tag.has_value();
  const char* id = tagged ? "t.card_id" : "c.card_id";
  std::string sql =
      "SELECT c.card_id, c.project_id, c.title, c.rel_path, c.parent_card_id, c.sort_key, "
      "c.created_at, c.updated_at, c.deleted_at, c.card_type FROM ";
  sql += tagged ? "card_tags t JOIN cards c ON c.card_id = t.card_id "
                  "WHERE t.project_id = ?1 AND t.tag = ?2 AND c.project_id = ?1"
                : "cards c WHERE c.project_id = ?1";
  sql += " AND c.deleted_at IS NULL";
  const auto* type = std::get_if<CardPageOfType>(&query.type);
  if (type)
    sql += " AND c.card_type = ?10";
  else if (std::holds_alternative<CardPageListed>(query.type))
    sql += " AND " + listed_types("c.card_type");
  if (std::holds_alternative<CardPageRoots>(query.parent))
    sql += " AND c.parent_card_id IS NULL";
  else if (children)
    sql += " AND c.parent_card_id = ?3";
  if (query.cursor.has_value()) {
    if (query.order == CardPageOrder::CardIdAsc) sql += std::string(" AND ") + id + " > ?4";
    // Row values, so the index scan starts at the cursor itself rather than walking the
    // entries that tie with it on the first column.
    else if (query.order == CardPageOrder::UpdatedDesc)
      sql += " AND (c.updated_at, c.card_id) < (?5, ?4)";
    else if (query.order == CardPageOrder::CreatedDesc)
      sql += " AND (c.created_at, c.card_id) < (?8, ?4)";
    else if (query.order == CardPageOrder::TitleAsc)
      sql += " AND (c.title_key, c.card_id) > (?9, ?4)";
    else
      sql += " AND (c.sort_key, c.card_id) > (?7, ?4)";
  }
  if (query.order == CardPageOrder::CardIdAsc)
    sql += std::string(" ORDER BY ") + id + " ASC LIMIT ?6;";
  else if (query.order == CardPageOrder::UpdatedDesc)
    sql += " ORDER BY c.updated_at DESC, c.card_id DESC LIMIT ?6;";
  else if (query.order == CardPageOrder::CreatedDesc)
    sql += " ORDER BY c.created_at DESC, c.card_id DESC LIMIT ?6;";
  else if (query.order == CardPageOrder::TitleAsc)
    sql += " ORDER BY c.title_key ASC, c.card_id ASC LIMIT ?6;";
  else
    sql += " ORDER BY c.sort_key ASC, c.card_id ASC LIMIT ?6;";
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &raw, nullptr) != SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare card collection page failed");
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(raw, sqlite3_finalize);
  bind_text(raw, 1, project_id);
  if (query.tag.has_value()) bind_text(raw, 2, holder::core::normalize_tag(*query.tag));
  if (children) bind_text(raw, 3, children->card_id);
  if (type) bind_text(raw, 10, type->card_type);
  if (query.cursor.has_value()) {
    bind_text(raw, 4, query.cursor->card_id);
    if (query.order == CardPageOrder::UpdatedDesc) bind_int64(raw, 5, *query.cursor->updated_at);
    if (query.order == CardPageOrder::SortKeyAsc) bind_double(raw, 7, *query.cursor->sort_key);
    if (query.order == CardPageOrder::CreatedDesc) bind_int64(raw, 8, *query.cursor->created_at);
    if (query.order == CardPageOrder::TitleAsc) bind_text(raw, 9, *query.cursor->title_key);
  }
  bind_int64(raw, 6, limit);
  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(raw);
    if (rc == SQLITE_ROW)
      out.push_back(read_card(raw));
    else if (rc == SQLITE_DONE)
      break;
    else
      throw_sqlite(db_.handle(), "card collection page failed");
  }
  return out;
}

std::vector<holder::model::Card> CardRepo::list_page_by_card_id(
    const std::string& project_id,
    const std::optional<std::string>& after_card_id,
    int limit
) const {
  CardPageQuery query;
  // An empty cursor sorts before every card_id, so it selects the first page, as no cursor does.
  if (after_card_id.has_value() && !after_card_id->empty())
    query.cursor = CardPageCursor{*after_card_id, std::nullopt};
  return list_collection_page(project_id, query, limit);
}

int CardRepo::count_listed(const std::string& project_id) const {
  const std::string sql =
      "SELECT COUNT(*) FROM cards WHERE project_id = ? AND deleted_at IS NULL AND " +
      listed_types("card_type") + ";";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare count all cards failed");
  }
  bind_text(stmt, 1, project_id);
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) { // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "count all cards failed"); // LCOV_EXCL_LINE
  }
  return 0; // LCOV_EXCL_LINE
}

std::optional<long long> CardRepo::last_change_at(const std::string& project_id) const {
  static constexpr const char* SQL =
      "SELECT MAX(updated_at), MAX(deleted_at) FROM cards WHERE project_id = ?;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare last card change failed"); // LCOV_EXCL_LINE
  }
  bind_text(stmt, 1, project_id);
  if (sqlite3_step(stmt) != SQLITE_ROW) {
    sqlite3_finalize(stmt); // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "last card change failed"); // LCOV_EXCL_LINE
  }
  std::optional<long long> latest;
  for (int column = 0; column < 2; ++column) {
    if (sqlite3_column_type(stmt, column) == SQLITE_NULL) continue;
    const auto at = static_cast<long long>(sqlite3_column_int64(stmt, column));
    if (!latest || at > *latest) latest = at;
  }
  sqlite3_finalize(stmt);
  return latest;
}

bool CardRepo::has_types(const std::string& project_id) const {
  static constexpr const char* SQL = "SELECT EXISTS(SELECT 1 FROM cards WHERE project_id = ? "
                                     "AND card_type IS NOT NULL AND deleted_at IS NULL);";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare check card types failed");
  sqlite3_bind_text(stmt, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  const bool found = rc == SQLITE_ROW && sqlite3_column_int(stmt, 0) != 0;
  sqlite3_finalize(stmt);
  if (rc != SQLITE_ROW) throw_sqlite(db_.handle(), "check card types failed");
  return found;
}

int CardRepo::count_listed_roots(const std::string& project_id) const {
  const std::string sql = "SELECT COUNT(*) FROM cards "
                          "WHERE project_id = ? AND parent_card_id IS NULL AND deleted_at IS NULL "
                          "AND " +
                          listed_types("card_type") + ";";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare count root cards failed");
  }
  bind_text(stmt, 1, project_id);
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) { // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "count root cards failed"); // LCOV_EXCL_LINE
  }
  return 0; // LCOV_EXCL_LINE
}

namespace {

int count_children(
    sqlite3* db,
    const std::string& project_id,
    const std::string& parent_card_id,
    bool listed_only
) {
  std::string sql = "SELECT COUNT(*) FROM cards "
                    "WHERE project_id = ? AND parent_card_id = ? AND deleted_at IS NULL";
  if (listed_only) sql += " AND " + listed_types("card_type");
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db, "prepare count child cards failed");
  }
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, parent_card_id);
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
  }
  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) { // LCOV_EXCL_LINE
    throw_sqlite(db, "count child cards failed"); // LCOV_EXCL_LINE
  }
  return 0; // LCOV_EXCL_LINE
}

} // namespace

int CardRepo::count_listed_children(
    const std::string& project_id,
    const std::string& parent_card_id
) const {
  return count_children(db_.handle(), project_id, parent_card_id, true);
}

int CardRepo::count_children_not_deleted(
    const std::string& project_id,
    const std::string& parent_card_id
) const {
  return count_children(db_.handle(), project_id, parent_card_id, false);
}

namespace {

// The first live card a neighbour query finds: one the main views show if they show [card], and
// otherwise one of its type. The query names the card's own values as :id,
// :updated, :parent and :sort, and each is bound only where it is used.
std::optional<holder::model::Card> first_neighbour(
    sqlite3* db,
    const std::string& where_and_order,
    const holder::model::Card& card
) {
  const bool listed = has_trait(card.card_type, CardTrait::Listed);
  const std::string sql = "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, "
                          "created_at, updated_at, deleted_at, card_type FROM cards "
                          "WHERE project_id = :project AND deleted_at IS NULL AND " +
                          (listed ? listed_types("card_type") : "card_type = :type") + " AND " +
                          where_and_order + " LIMIT 1;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db, "prepare card neighbour failed"); // LCOV_EXCL_LINE
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  const auto index = [stmt](const char* name) {
    return sqlite3_bind_parameter_index(stmt, name);
  };
  bind_text(stmt, index(":project"), card.project_id);
  bind_text(stmt, index(":id"), card.card_id);
  if (const int i = index(":updated")) bind_int64(stmt, i, card.updated_at);
  if (const int i = index(":parent")) bind_text_optional(stmt, i, card.parent_card_id);
  if (const int i = index(":type")) bind_text_optional(stmt, i, card.card_type);
  if (const int i = index(":sort")) bind_double(stmt, i, card.sort_key);
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) return read_card(stmt);
  if (rc != SQLITE_DONE) throw_sqlite(db, "find card neighbour failed"); // LCOV_EXCL_LINE
  return std::nullopt;
}

} // namespace

namespace {

// Live cards whose [column] is from [first] to [last], in that column's order and then by card ID.
std::vector<holder::model::Card> cards_between(
    sqlite3* db,
    const std::string& sql,
    const std::string& project_id,
    long long first,
    long long last
) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db, "prepare cards in a window failed"); // LCOV_EXCL_LINE
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  bind_text(stmt, 1, project_id);
  bind_int64(stmt, 2, first);
  bind_int64(stmt, 3, last);
  std::vector<holder::model::Card> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) throw_sqlite(db, "cards in a window failed"); // LCOV_EXCL_LINE
    out.push_back(read_card(stmt));
  }
  return out;
}

} // namespace

std::vector<holder::model::Card> CardRepo::list_created_between(
    const std::string& project_id,
    long long first,
    long long last
) const {
  return cards_between(
      db_.handle(),
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, created_at, "
      "updated_at, deleted_at, card_type FROM cards WHERE project_id = ?1 AND created_at BETWEEN ?2 AND ?3 "
      "AND deleted_at IS NULL AND " +
          listed_types("card_type") + " ORDER BY created_at, card_id;",
      project_id,
      first,
      last
  );
}

std::vector<holder::model::Card> CardRepo::list_updated_between(
    const std::string& project_id,
    long long first,
    long long last
) const {
  return cards_between(
      db_.handle(),
      "SELECT card_id, project_id, title, rel_path, parent_card_id, sort_key, created_at, "
      "updated_at, deleted_at, card_type FROM cards WHERE project_id = ?1 AND updated_at BETWEEN ?2 AND ?3 "
      "AND updated_at != created_at AND deleted_at IS NULL AND " +
          listed_types("card_type") + " ORDER BY updated_at, card_id;",
      project_id,
      first,
      last
  );
}

CardNeighbourCards CardRepo::find_neighbours(const holder::model::Card& card) const {
  return {
      .newer = first_neighbour(
          db_.handle(),
          "(updated_at, card_id) > (:updated, :id) ORDER BY updated_at ASC, card_id ASC",
          card
      ),
      .older = first_neighbour(
          db_.handle(),
          "(updated_at, card_id) < (:updated, :id) ORDER BY updated_at DESC, card_id DESC",
          card
      ),
      .next_sibling = first_neighbour(
          db_.handle(),
          "parent_card_id IS :parent AND (sort_key, card_id) > (:sort, :id) "
          "ORDER BY sort_key ASC, card_id ASC",
          card
      ),
      .previous_sibling = first_neighbour(
          db_.handle(),
          "parent_card_id IS :parent AND (sort_key, card_id) < (:sort, :id) "
          "ORDER BY sort_key DESC, card_id DESC",
          card
      ),
  };
}

std::optional<double> CardRepo::next_sort_key(
    const std::string& project_id,
    const std::optional<std::string>& parent_card_id
) const {
  static constexpr const char* SQL_ROOT =
      "SELECT COALESCE(MAX(sort_key), -1.0) "
      "FROM cards WHERE project_id = ? AND parent_card_id IS NULL AND deleted_at IS NULL;";
  static constexpr const char* SQL_CHILDREN =
      "SELECT COALESCE(MAX(sort_key), -1.0) "
      "FROM cards WHERE project_id = ? AND parent_card_id = ? AND deleted_at IS NULL;";

  const char* sql = parent_card_id.has_value() ? SQL_CHILDREN : SQL_ROOT;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare next sort_key failed");
  }

  bind_text(stmt, 1, project_id);
  if (parent_card_id.has_value()) {
    bind_text(stmt, 2, parent_card_id.value());
  }

  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const double last = sqlite3_column_double(stmt, 0);
    sqlite3_finalize(stmt);
    const double next = last + 1.0;
    if (!std::isfinite(next) || next <= last) return std::nullopt;
    return next;
  }

  sqlite3_finalize(stmt); // LCOV_EXCL_LINE
  if (rc != SQLITE_DONE) { // LCOV_EXCL_LINE
    throw_sqlite(db_.handle(), "next sort_key query failed"); // LCOV_EXCL_LINE
  }
  return std::nullopt; // LCOV_EXCL_LINE
}

void CardRepo::update_title(
    const std::string& card_id,
    const std::string& title,
    long long updated_at
) {
  static constexpr const char* SQL =
      "UPDATE cards SET title = ?, updated_at = ?, title_key = ? WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare update card title failed");
  }

  bind_text(stmt, 1, title);
  bind_int64(stmt, 2, updated_at);
  bind_text(stmt, 3, title_key(title));
  bind_text(stmt, 4, card_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "update card title failed");
  }
}

void CardRepo::touch_updated(const std::string& card_id, long long updated_at) {
  static constexpr const char* SQL = "UPDATE cards SET updated_at = ? WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare touch card failed");
  }

  bind_int64(stmt, 1, updated_at);
  bind_text(stmt, 2, card_id);

  const int rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    throw_card_step_error(stmt, "touch card failed", rc);
  }
  sqlite3_finalize(stmt);
}

void CardRepo::soft_delete(const std::string& card_id, long long deleted_at, long long updated_at) {
  static constexpr const char* SQL =
      "UPDATE cards SET deleted_at = ?, updated_at = ? WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare soft delete card failed");
  }

  bind_int64(stmt, 1, deleted_at);
  bind_int64(stmt, 2, updated_at);
  bind_text(stmt, 3, card_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "soft delete card failed");
  }
}

void CardRepo::restore(const std::string& card_id, long long updated_at) {
  static constexpr const char* SQL =
      "UPDATE cards SET deleted_at = NULL, updated_at = ? WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare restore card failed");
  }

  bind_int64(stmt, 1, updated_at);
  bind_text(stmt, 2, card_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "restore card failed");
  }
}

void CardRepo::restore_snapshot(const holder::model::Card& card) {
  static constexpr const char* SQL =
      "UPDATE cards SET title = ?, parent_card_id = ?, sort_key = ?, updated_at = ?, "
      "deleted_at = ?, rel_path = ?, title_key = ?, card_type = ? WHERE card_id = ?;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare restore card snapshot failed");
  }

  bind_text(stmt, 1, card.title);
  bind_text_optional(stmt, 2, card.parent_card_id);
  bind_double(stmt, 3, card.sort_key);
  bind_int64(stmt, 4, card.updated_at);
  bind_int64_optional(stmt, 5, card.deleted_at);
  bind_text(stmt, 6, card.rel_path);
  bind_text(stmt, 7, title_key(card.title));
  bind_text_optional(stmt, 8, card.card_type);
  bind_text(stmt, 9, card.card_id);

  const int rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    throw_card_step_error(stmt, "restore card snapshot failed", rc);
  }
  sqlite3_finalize(stmt);
}

void CardRepo::remove(const std::string& card_id) {
  static constexpr const char* SQL = "DELETE FROM cards WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare delete card failed");
  }

  bind_text(stmt, 1, card_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "delete card failed");
  }
}

void CardRepo::move(
    const std::string& card_id,
    const std::optional<std::string>& parent_card_id,
    double sort_key,
    long long updated_at
) {
  static constexpr const char* SQL =
      "UPDATE cards SET parent_card_id = ?, sort_key = ?, updated_at = ? WHERE card_id = ?;";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare move card failed");
  }

  bind_text_optional(stmt, 1, parent_card_id);
  bind_double(stmt, 2, sort_key);
  bind_int64(stmt, 3, updated_at);
  bind_text(stmt, 4, card_id);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "move card failed");
  }
}

std::vector<holder::model::Card> CardRepo::list_recent_page(
    const std::string& project_id,
    const std::optional<long long>& before_updated_at,
    const std::optional<std::string>& before_card_id,
    int limit
) const {
  CardPageQuery query;
  query.order = CardPageOrder::UpdatedDesc;
  // As before, a card_id without updated_at selects the first page.
  if (before_updated_at.has_value()) {
    if (!before_card_id.has_value() || before_card_id->empty())
      throw std::invalid_argument("before_card_id is required with before_updated_at");
    query.cursor = CardPageCursor{*before_card_id, before_updated_at};
  }
  return list_collection_page(project_id, query, limit);
}

} // namespace holder::card
