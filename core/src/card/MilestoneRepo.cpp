#include "card/MilestoneRepo.h"

#include <sqlite3.h>

#include <memory>
#include <stdexcept>

namespace holder::card {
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

holder::model::Milestone read_milestone(sqlite3_stmt* stmt) {
  holder::model::Milestone milestone;
  milestone.milestone_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
  milestone.project_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
  milestone.card_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
  if (sqlite3_column_type(stmt, 3) == SQLITE_NULL) {
    milestone.kind.reset();
  } else {
    milestone.kind = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
  }
  if (sqlite3_column_type(stmt, 4) == SQLITE_NULL) {
    milestone.description.reset();
  } else {
    milestone.description = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
  }
  milestone.created_at = sqlite3_column_int64(stmt, 5);
  milestone.updated_at = sqlite3_column_int64(stmt, 6);
  milestone.outcome = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
  return milestone;
} // LCOV_EXCL_LINE

auto prepare(sqlite3* db, const char* sql) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db, "prepare milestone query failed");
  return std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>(stmt, sqlite3_finalize);
}

void load_details(sqlite3* db, holder::model::Milestone& milestone) {
  static constexpr const char* SQL = "SELECT role, date_value, datetime_value FROM milestone_dates "
                                     "WHERE milestone_id = ? ORDER BY position;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, SQL, -1, &stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db, "prepare milestone dates failed");
  bind_text(stmt, 1, milestone.milestone_id);
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) {
      sqlite3_finalize(stmt);
      throw_sqlite(db, "list milestone dates failed");
    }
    holder::model::MilestoneDate value;
    value.role = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    if (sqlite3_column_type(stmt, 1) != SQLITE_NULL)
      value.date = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    if (sqlite3_column_type(stmt, 2) != SQLITE_NULL)
      value.datetime = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    milestone.dates.push_back(std::move(value));
  }
  sqlite3_finalize(stmt);

  auto people = prepare(
      db,
      "SELECT identity_id, role FROM milestone_people "
      "WHERE milestone_id = ? ORDER BY position;"
  );
  bind_text(people.get(), 1, milestone.milestone_id);
  int rc;
  while ((rc = sqlite3_step(people.get())) == SQLITE_ROW)
    milestone.people.push_back(
        {reinterpret_cast<const char*>(sqlite3_column_text(people.get(), 0)),
         reinterpret_cast<const char*>(sqlite3_column_text(people.get(), 1))}
    );
  if (rc != SQLITE_DONE) throw_sqlite(db, "list milestone people failed");
}

} // namespace

bool MilestoneRepo::has_resolutions(const std::string& project_id) const {
  auto stmt = prepare(
      db_.handle(),
      "SELECT 1 FROM milestones m JOIN cards c ON c.card_id = m.card_id "
      "WHERE m.project_id = ? AND m.outcome <> 'outstanding' AND c.deleted_at IS NULL LIMIT 1;"
  );
  bind_text(stmt.get(), 1, project_id);
  const int rc = sqlite3_step(stmt.get());
  if (rc != SQLITE_ROW && rc != SQLITE_DONE)
    throw_sqlite(db_.handle(), "check milestone outcomes failed");
  return rc == SQLITE_ROW;
}

bool MilestoneRepo::has_people(const std::string& project_id) const {
  auto stmt = prepare(
      db_.handle(),
      "SELECT 1 FROM milestones m JOIN cards c ON c.card_id = m.card_id "
      "JOIN milestone_people p ON p.milestone_id = m.milestone_id "
      "WHERE m.project_id = ? AND c.deleted_at IS NULL LIMIT 1;"
  );
  bind_text(stmt.get(), 1, project_id);
  const int rc = sqlite3_step(stmt.get());
  if (rc != SQLITE_ROW && rc != SQLITE_DONE)
    throw_sqlite(db_.handle(), "check milestone people failed");
  return rc == SQLITE_ROW;
}

MilestoneRepo::MilestoneRepo(holder::platform::Db& db)
    : db_(db) {}

void MilestoneRepo::replace_for_card(
    const std::string& project_id,
    const std::string& card_id,
    const std::vector<holder::model::Milestone>& milestones
) {
  for (const auto& milestone : milestones) {
    if (milestone.project_id != project_id || milestone.card_id != card_id)
      throw std::runtime_error("milestone project_id/card_id mismatch");
    holder::model::validate_milestone_people(milestone.people);
    holder::model::validate_milestone_outcome(milestone.outcome);
    for (const auto& value : milestone.dates)
      holder::model::validate_milestone_date(value);
  }
  static constexpr const char* DELETE_DATES_SQL =
      "DELETE FROM milestone_dates WHERE milestone_id IN "
      "(SELECT milestone_id FROM milestones WHERE project_id = ? AND card_id = ?);";
  sqlite3_stmt* delete_dates_stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), DELETE_DATES_SQL, -1, &delete_dates_stmt, nullptr) !=
      SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare delete milestone dates failed");
  bind_text(delete_dates_stmt, 1, project_id);
  bind_text(delete_dates_stmt, 2, card_id);
  const int delete_dates_rc = sqlite3_step(delete_dates_stmt);
  sqlite3_finalize(delete_dates_stmt);
  if (delete_dates_rc != SQLITE_DONE) throw_sqlite(db_.handle(), "delete milestone dates failed");

  static constexpr const char* DELETE_SQL =
      "DELETE FROM milestones WHERE project_id = ? AND card_id = ?;";
  sqlite3_stmt* delete_stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), DELETE_SQL, -1, &delete_stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare delete milestones failed");
  }
  bind_text(delete_stmt, 1, project_id);
  bind_text(delete_stmt, 2, card_id);
  const int delete_rc = sqlite3_step(delete_stmt);
  sqlite3_finalize(delete_stmt);
  if (delete_rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "delete milestones failed"); // LCOV_EXCL_LINE
  }

  if (milestones.empty()) {
    return;
  }

  static constexpr const char* INSERT_SQL =
      "INSERT INTO milestones(milestone_id, project_id, card_id, kind, description, "
      "created_at, updated_at, outcome) VALUES(?, ?, ?, ?, ?, ?, ?, ?);";
  static constexpr const char* INSERT_DATE_SQL =
      "INSERT INTO milestone_dates(milestone_id, position, role, date_value, datetime_value, "
      "at_epoch) VALUES(?, ?, ?, ?, ?, ?);";
  sqlite3_stmt* insert_stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), INSERT_SQL, -1, &insert_stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare insert milestone failed"); // LCOV_EXCL_LINE
  }

  sqlite3_stmt* insert_date_stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), INSERT_DATE_SQL, -1, &insert_date_stmt, nullptr) !=
      SQLITE_OK) {
    sqlite3_finalize(insert_stmt);
    throw_sqlite(db_.handle(), "prepare insert milestone date failed");
  }

  for (const auto& milestone : milestones) {

    sqlite3_reset(insert_stmt);
    sqlite3_clear_bindings(insert_stmt);

    bind_text(insert_stmt, 1, milestone.milestone_id);
    bind_text(insert_stmt, 2, milestone.project_id);
    bind_text(insert_stmt, 3, milestone.card_id);
    bind_text_optional(insert_stmt, 4, milestone.kind);
    bind_text_optional(insert_stmt, 5, milestone.description);
    bind_int64(insert_stmt, 6, milestone.created_at);
    bind_int64(insert_stmt, 7, milestone.updated_at);
    bind_text(insert_stmt, 8, milestone.outcome);

    const int rc = sqlite3_step(insert_stmt);
    if (rc != SQLITE_DONE) {
      const std::string error = sqlite3_errmsg(db_.handle());
      sqlite3_finalize(insert_stmt);
      sqlite3_finalize(insert_date_stmt);
      throw std::runtime_error("insert milestone failed: " + error);
    }
    for (std::size_t position = 0; position < milestone.dates.size(); ++position) {
      const auto& value = milestone.dates[position];
      sqlite3_reset(insert_date_stmt);
      sqlite3_clear_bindings(insert_date_stmt);
      bind_text(insert_date_stmt, 1, milestone.milestone_id);
      bind_int64(insert_date_stmt, 2, static_cast<long long>(position));
      bind_text(insert_date_stmt, 3, value.role);
      bind_text_optional(insert_date_stmt, 4, value.date);
      bind_text_optional(insert_date_stmt, 5, value.datetime);
      if (value.datetime)
        bind_int64(insert_date_stmt, 6, holder::model::milestone_datetime_epoch(*value.datetime));
      else
        sqlite3_bind_null(insert_date_stmt, 6);
      if (sqlite3_step(insert_date_stmt) != SQLITE_DONE) {
        const std::string error = sqlite3_errmsg(db_.handle());
        sqlite3_finalize(insert_stmt);
        sqlite3_finalize(insert_date_stmt);
        throw std::runtime_error("insert milestone date failed: " + error);
      }
    }
  }

  sqlite3_finalize(insert_stmt);
  sqlite3_finalize(insert_date_stmt);

  auto insert = prepare(
      db_.handle(),
      "INSERT INTO milestone_people "
      "(milestone_id, position, identity_id, role) VALUES(?, ?, ?, ?);"
  );
  for (const auto& milestone : milestones) {
    long long position = 0;
    for (const auto& person : milestone.people) {
      sqlite3_reset(insert.get());
      bind_text(insert.get(), 1, milestone.milestone_id);
      bind_int64(insert.get(), 2, position++);
      bind_text(insert.get(), 3, person.identity_id);
      bind_text(insert.get(), 4, person.role);
      if (sqlite3_step(insert.get()) != SQLITE_DONE)
        throw_sqlite(db_.handle(), "insert milestone person failed");
    }
  }
}

void MilestoneRepo::delete_for_card(const std::string& project_id, const std::string& card_id) {
  static constexpr const char* DATES_SQL =
      "DELETE FROM milestone_dates WHERE milestone_id IN "
      "(SELECT milestone_id FROM milestones WHERE project_id = ? AND card_id = ?);";
  sqlite3_stmt* dates_stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), DATES_SQL, -1, &dates_stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare delete milestone dates failed");
  bind_text(dates_stmt, 1, project_id);
  bind_text(dates_stmt, 2, card_id);
  const int dates_rc = sqlite3_step(dates_stmt);
  sqlite3_finalize(dates_stmt);
  if (dates_rc != SQLITE_DONE) throw_sqlite(db_.handle(), "delete milestone dates failed");
  static constexpr const char* SQL = "DELETE FROM milestones WHERE project_id = ? AND card_id = ?;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare delete milestones failed");
  }
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, card_id);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    throw_sqlite(db_.handle(), "delete milestones failed"); // LCOV_EXCL_LINE
  }
}

std::vector<holder::model::Milestone> MilestoneRepo::list_for_card(
    const std::string& project_id,
    const std::string& card_id
) const {
  static constexpr const char* SQL =
      "SELECT milestone_id, project_id, card_id, kind, description, "
      "created_at, updated_at, outcome FROM milestones WHERE project_id = ? AND card_id = ? "
      "ORDER BY created_at ASC, milestone_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare list milestones for card failed");
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, card_id);

  std::vector<holder::model::Milestone> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      auto milestone = read_milestone(stmt);
      load_details(db_.handle(), milestone);
      out.push_back(std::move(milestone));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    throw_sqlite(db_.handle(), "list milestones for card failed");
  }
  return out;
} // LCOV_EXCL_LINE

PersonMilestonePage MilestoneRepo::list_for_person(
    const std::string& project_id,
    const std::string& identity_id,
    const PersonMilestoneQuery& query,
    int limit
) const {
  if (limit < 1 || limit > 1000) throw std::invalid_argument("invalid milestone page limit");
  // Start with the person's index even on a project with no SQLite statistics. The second
  // role must belong to the same milestone. All date tests must match one date row.
  // YYYYMMDD is a sortable integer for the cursor without inventing a time zone for a day.
  // Negating the earliest start gives upcoming meetings the same descending keyset order.
  // These values come from four-digit years, so negation is safe even before 1970.
  static constexpr const char* sql = R"SQL(
SELECT m.milestone_id, m.project_id, m.card_id, m.kind, m.description,
       m.created_at, m.updated_at, m.outcome,
       CASE WHEN ?15 AND ?8 IS NOT NULL THEN -CAST(replace(MIN(d.date_value), '-', '') AS INTEGER)
            WHEN ?15 THEN -MIN(d.at_epoch)
            WHEN ?8 IS NOT NULL OR ?9 IS NOT NULL THEN CAST(replace(MAX(d.date_value), '-', '') AS INTEGER)
            WHEN ?10 IS NOT NULL OR ?11 IS NOT NULL THEN MAX(d.at_epoch)
            ELSE m.created_at END AS matched_time
FROM milestone_people p
CROSS JOIN milestones m ON m.milestone_id = p.milestone_id
JOIN cards c ON c.card_id = m.card_id AND c.project_id = m.project_id
LEFT JOIN milestone_dates d ON d.milestone_id = m.milestone_id
WHERE m.project_id = ?1 AND c.deleted_at IS NULL AND p.identity_id = ?2
  AND (?3 IS NULL OR p.role = ?3)
  AND (?4 IS NULL OR EXISTS (
    SELECT 1 FROM milestone_people other
    WHERE other.milestone_id = m.milestone_id AND other.identity_id = ?4
      AND other.role = CASE p.role WHEN 'responsible' THEN 'promised_to'
                                   WHEN 'promised_to' THEN 'responsible'
                                   WHEN 'participant' THEN 'participant' END))
  AND (NOT (?15 OR ?16) OR NOT EXISTS (
    SELECT 1 FROM milestone_dates seen
    WHERE seen.milestone_id = m.milestone_id AND seen.role = 'occurred'))
  AND (?5 IS NULL OR m.outcome = ?5)
  AND (?6 IS NULL OR m.kind = ?6)
  AND (?7 IS NULL OR d.role = ?7)
  AND (?8 IS NULL OR d.date_value >= ?8)
  AND (?9 IS NULL OR CASE WHEN ?16 THEN d.date_value < ?9 ELSE d.date_value <= ?9 END)
  AND (?10 IS NULL OR d.at_epoch >= ?10)
  AND (?11 IS NULL OR CASE WHEN ?16 THEN d.at_epoch < ?11 ELSE d.at_epoch <= ?11 END)
GROUP BY m.milestone_id
HAVING ?12 IS NULL OR matched_time < ?12 OR (matched_time = ?12 AND m.milestone_id > ?13)
ORDER BY matched_time DESC, m.milestone_id ASC LIMIT ?14
)SQL";
  auto statement = prepare(db_.handle(), sql);
  auto* stmt = statement.get();
  bind_text(stmt, 1, project_id);
  bind_text(stmt, 2, identity_id);
  bind_text_optional(stmt, 3, query.role);
  bind_text_optional(stmt, 4, query.counterpart_id);
  bind_text_optional(stmt, 5, query.outcome);
  bind_text_optional(stmt, 6, query.kind);
  bind_text_optional(stmt, 7, query.date_role);
  bind_text_optional(stmt, 8, query.first_day);
  bind_text_optional(stmt, 9, query.last_day);
  if (query.first_instant) bind_int64(stmt, 10, *query.first_instant);
  if (query.last_instant) bind_int64(stmt, 11, *query.last_instant);
  if (query.after) {
    bind_int64(stmt, 12, query.after->sort_key);
    bind_text(stmt, 13, query.after->milestone_id);
  }
  bind_int64(stmt, 14, limit + 1);
  bind_int64(stmt, 15, query.meeting_section == MeetingSection::Upcoming);
  bind_int64(stmt, 16, query.meeting_section == MeetingSection::Unconfirmed);
  PersonMilestonePage page;
  long long last_key = 0;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) throw_sqlite(db_.handle(), "list milestones for person failed");
    if (page.items.size() == static_cast<std::size_t>(limit)) {
      page.next = MilestonePosition{last_key, page.items.back().milestone_id};
      break;
    }
    last_key = sqlite3_column_int64(stmt, 8);
    auto milestone = read_milestone(stmt);
    load_details(db_.handle(), milestone);
    page.items.push_back(std::move(milestone));
  }
  return page;
}

std::vector<holder::model::Milestone> MilestoneRepo::list_in_range(
    const std::string& project_id,
    long long from,
    long long to
) const {
  // The old epoch API projects calendar dates to UTC midnight solely for its timestamp view.
  static constexpr const char* SQL =
      "SELECT m.milestone_id, m.project_id, m.card_id, m.kind, m.description, "
      "m.created_at, m.updated_at, m.outcome "
      "FROM milestones m "
      "JOIN milestone_dates d ON d.milestone_id = m.milestone_id "
      "JOIN cards c ON c.card_id = m.card_id "
      "WHERE m.project_id = ? AND d.role = 'start' AND c.deleted_at IS NULL "
      "AND COALESCE(d.at_epoch, CAST(strftime('%s', d.date_value) AS INTEGER)) BETWEEN ? AND ? "
      "GROUP BY m.milestone_id "
      "ORDER BY MIN(COALESCE(d.at_epoch, CAST(strftime('%s', d.date_value) AS INTEGER))) ASC, "
      "m.milestone_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare list milestones in range failed");
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  bind_text(stmt, 1, project_id);
  bind_int64(stmt, 2, from);
  bind_int64(stmt, 3, to);
  std::vector<holder::model::Milestone> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) {
      throw_sqlite(db_.handle(), "list milestones in range failed");
    }
    auto milestone = read_milestone(stmt);
    load_details(db_.handle(), milestone);
    const bool has_end =
        std::any_of(milestone.dates.begin(), milestone.dates.end(), [](const auto& value) {
          return value.role == "end";
        });
    if (holder::model::milestone_unique_date_for_role(milestone, "start") &&
        (!has_end || holder::model::milestone_unique_date_for_role(milestone, "end")))
      out.push_back(std::move(milestone));
  }
  return out;
}

std::vector<holder::model::Milestone> MilestoneRepo::list_instants_in_range(
    const std::string& project_id,
    const std::optional<std::string>& role,
    long long from,
    long long to
) const {
  if (role && role->empty()) throw std::invalid_argument("milestone date role must not be empty");
  static constexpr const char* SQL =
      "SELECT m.milestone_id, m.project_id, m.card_id, m.kind, m.description, "
      "m.created_at, m.updated_at, m.outcome "
      "FROM milestones m "
      "JOIN milestone_dates d ON d.milestone_id = m.milestone_id "
      "JOIN cards c ON c.card_id = m.card_id "
      "WHERE m.project_id = ? AND (?2 IS NULL OR d.role = ?2) AND c.deleted_at IS NULL "
      "AND d.at_epoch >= ? AND d.at_epoch <= ? "
      "GROUP BY m.milestone_id ORDER BY MIN(d.at_epoch) ASC, m.milestone_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK) {
    throw_sqlite(db_.handle(), "prepare list milestones in range failed");
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  bind_text(stmt, 1, project_id);
  if (role)
    bind_text(stmt, 2, *role);
  else
    sqlite3_bind_null(stmt, 2);
  bind_int64(stmt, 3, from);
  bind_int64(stmt, 4, to);

  std::vector<holder::model::Milestone> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
      auto milestone = read_milestone(stmt);
      load_details(db_.handle(), milestone);
      out.push_back(std::move(milestone));
      continue;
    }
    if (rc == SQLITE_DONE) break;
    throw_sqlite(db_.handle(), "list milestones in range failed");
  }
  return out;
} // LCOV_EXCL_LINE

std::vector<holder::model::Milestone> MilestoneRepo::list_days_in_range(
    const std::string& project_id,
    const std::optional<std::string>& role,
    const std::string& from,
    const std::string& to
) const {
  if (role && role->empty()) throw std::invalid_argument("milestone date role must not be empty");
  if (from.size() != 10 || to.size() != 10)
    throw std::invalid_argument("milestone day range must use YYYY-MM-DD");
  holder::model::milestone_calendar_day(from);
  holder::model::milestone_calendar_day(to);
  static constexpr const char* SQL =
      "SELECT m.milestone_id, m.project_id, m.card_id, m.kind, m.description, "
      "m.created_at, m.updated_at, m.outcome "
      "FROM milestones m "
      "JOIN milestone_dates d ON d.milestone_id = m.milestone_id "
      "JOIN cards c ON c.card_id = m.card_id "
      "WHERE m.project_id = ? AND (?2 IS NULL OR d.role = ?2) AND c.deleted_at IS NULL "
      "AND d.date_value >= ? AND d.date_value <= ? "
      "GROUP BY m.milestone_id ORDER BY MIN(d.date_value) ASC, m.milestone_id ASC;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.handle(), SQL, -1, &stmt, nullptr) != SQLITE_OK)
    throw_sqlite(db_.handle(), "prepare list milestone days failed");
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      stmt,
      sqlite3_finalize
  );
  bind_text(stmt, 1, project_id);
  if (role)
    bind_text(stmt, 2, *role);
  else
    sqlite3_bind_null(stmt, 2);
  bind_text(stmt, 3, from);
  bind_text(stmt, 4, to);
  std::vector<holder::model::Milestone> out;
  while (true) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) break;
    if (rc != SQLITE_ROW) {
      throw_sqlite(db_.handle(), "list milestone days failed");
    }
    auto milestone = read_milestone(stmt);
    load_details(db_.handle(), milestone);
    out.push_back(std::move(milestone));
  }
  return out;
}

} // namespace holder::card
