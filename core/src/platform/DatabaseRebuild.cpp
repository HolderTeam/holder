#include "platform/DatabaseRebuild.h"

#include "ai/AiMessagePaths.h"
#include "ai/AiThreadManifest.h"
#include "card/CardMutation.h"
#include "card/CardPaths.h"
#include "git/RepoLocks.h"
#include "home/FollowHome.h"
#include "home/Home.h"
#include "identity/IdentityStore.h"
#include "index/FtsIndexer.h"
#include "platform/Fs.h"
#include "platform/Migrations.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "resource/ResourcePaths.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <process.h>
#endif

namespace holder::platform {
namespace {

constexpr int kReadinessVersion = 1;

// A fixed ".tmp" name would let two concurrent writers race on the same temp file
// before either atomic rename happens, corrupting it. Make each writer's temp file
// unique.
std::string unique_temp_suffix() {
  static std::atomic<unsigned long long> counter{0};
#ifdef _WIN32
  const auto pid = static_cast<unsigned long>(::_getpid());
#else
  const auto pid = static_cast<unsigned long>(::getpid());
#endif
  return "." + std::to_string(pid) + "." + std::to_string(counter.fetch_add(1));
}

bool is_sqlite_corruption_failure(int code) {
  switch (code & 0xff) {
  case SQLITE_ERROR:
  case SQLITE_CORRUPT:
  case SQLITE_FORMAT:
  case SQLITE_NOTADB:
    return true;
  // The remaining default outcomes require a failure inside a fixed SQLite
  // operation on a handle owned entirely by inspect_database_health().
  default: // LCOV_EXCL_LINE
    return false; // LCOV_EXCL_LINE
  }
}

std::string health_name(DatabaseHealth health) {
  switch (health) {
  case DatabaseHealth::Missing:
    return "missing";
  case DatabaseHealth::Healthy:
    return "healthy";
  case DatabaseHealth::Corrupt:
    return "corrupt";
  // rebuild_database_projection rejects IoError before constructing a report.
  // LCOV_EXCL_START
  case DatabaseHealth::IoError:
    return "io_error";
    // LCOV_EXCL_STOP
  }
  return "unknown"; // LCOV_EXCL_LINE
}

std::vector<std::filesystem::path> normalized_roots(std::vector<std::filesystem::path> roots) {
  for (auto& root : roots) {
    std::error_code ec;
    const auto canonical = std::filesystem::weakly_canonical(root, ec);
    if (!ec) root = canonical;
  }
  std::sort(roots.begin(), roots.end());
  roots.erase(std::unique(roots.begin(), roots.end()), roots.end());
  return roots;
}

std::map<std::string, long long> durable_counts(Db& db, bool include_identities) {
  std::vector<std::string> tables = {
      "projects",
      "cards",
      "card_links",
      "milestones",
      "resources",
      "resource_metadata",
      "storage_locations",
      "assets",
      "asset_placements",
      "ai_threads",
      "ai_messages",
  };
  if (include_identities) {
    tables.emplace_back("identities");
    tables.emplace_back("claims");
  }
  std::map<std::string, long long> result;
  for (const auto& table : tables) {
    sqlite3_stmt* stmt = nullptr;
    const auto sql = "SELECT COUNT(*) FROM " + table + ";";
    if (sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
      throw std::runtime_error("failed to count " + table + ": " + sqlite3_errmsg(db.handle()));
    }
    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
      sqlite3_finalize(stmt);
      throw std::runtime_error("failed to count " + table);
    }
    result[table] = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
  }
  return result;
}

void validate_database(Db& db, int expected_schema_version) {
  auto check = [&](const std::string& pragma, const std::string& expected) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle(), pragma.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
      throw std::runtime_error("database validation prepare failed");
    }
    const int rc = sqlite3_step(stmt);
    const std::string value = rc == SQLITE_ROW && sqlite3_column_text(stmt, 0)
                                  ? reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
                                  : std::string();
    sqlite3_finalize(stmt);
    if (value != expected) throw std::runtime_error("database validation failed: " + pragma);
  };
  check("PRAGMA integrity_check;", "ok");

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.handle(), "PRAGMA foreign_key_check;", -1, &stmt, nullptr) !=
      SQLITE_OK) {
    throw std::runtime_error("foreign key validation prepare failed");
  }
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) throw std::runtime_error("foreign key validation failed");
  if (expected_schema_version > 0) {
    Migrations::ensure_schema_version(db, expected_schema_version);
  }
}

std::filesystem::path unique_backup_dir(const std::filesystem::path& backup_root, bool corrupt) {
  const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch()
  )
                             .count();
  for (int suffix = 0; suffix < 1000; ++suffix) {
    const auto name = std::string(corrupt ? "quarantine-" : "backup-") + std::to_string(timestamp) +
                      (suffix == 0 ? "" : "-" + std::to_string(suffix));
    const auto candidate = backup_root / name;
    if (!std::filesystem::exists(candidate)) return candidate;
  }
  // Requires 1,000 pre-existing same-second backup names. The bound prevents
  // an infinite loop but is not a practical runtime state.
  throw std::runtime_error("unable to allocate database backup directory"); // LCOV_EXCL_LINE
}

void use_delete_journal_for_rebuild(Db& db) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.handle(), "PRAGMA journal_mode = DELETE;", -1, &stmt, nullptr) !=
      SQLITE_OK) {
    // This fixed pragma runs on a newly opened private database before hooks;
    // failure requires an SQLite runtime/allocation fault.
    throw std::runtime_error("failed to prepare rebuild journal mode"); // LCOV_EXCL_LINE
  }
  const int rc = sqlite3_step(stmt);
  const std::string mode = rc == SQLITE_ROW && sqlite3_column_text(stmt, 0)
                               ? reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
                               : std::string();
  sqlite3_finalize(stmt);
  if (mode != "delete") {
    throw std::runtime_error("failed to switch rebuild database out of WAL mode"); // LCOV_EXCL_LINE
  }
}

std::filesystem::path with_suffix(std::filesystem::path path, const char* suffix) {
  path += suffix;
  return path;
}

void remove_rebuild_sidecars(const std::filesystem::path& database_path) {
  for (const auto& path : {
           with_suffix(database_path, "-wal"),
           with_suffix(database_path, "-shm"),
       }) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
    if (ec) {
      throw std::runtime_error(
          "failed to remove rebuild database sidecar " + path_to_utf8(path) + ": " + ec.message()
      );
    }
  }
}

void sync_directory(const std::filesystem::path& path) {
#ifndef _WIN32
  const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY);
  if (fd < 0) throw std::runtime_error("failed to open database directory for fsync");
  const int rc = ::fsync(fd);
  ::close(fd);
  if (rc != 0) throw std::runtime_error("failed to fsync database directory");
#else
  (void)path;
#endif
}

void require_file_rows(
    Db& db,
    const std::string& label,
    const std::string& sql,
    bool except_waiting_projects = false
) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
    throw std::runtime_error("prepare durable ownership audit failed for " + label);
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const auto* root_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    const auto* rel_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    if (except_waiting_projects && root_text &&
        std::filesystem::exists(path_from_utf8(root_text) / holder::project::kPendingRecoveryPath))
      continue;
    if (!root_text || !rel_text ||
        !std::filesystem::is_regular_file(path_from_utf8(root_text) / rel_text)) {
      sqlite3_finalize(stmt);
      throw std::runtime_error(label + " exists only in SQLite or has a missing durable file");
    }
  }
  sqlite3_finalize(stmt);
}

void populate_report(
    DatabaseRebuildReport& report,
    const std::map<std::string, long long>& counts
) {
  report.projects = static_cast<std::size_t>(counts.at("projects"));
  report.cards = static_cast<std::size_t>(counts.at("cards"));
  report.ai_threads = static_cast<std::size_t>(counts.at("ai_threads"));
  report.ai_messages = static_cast<std::size_t>(counts.at("ai_messages"));
  report.resources = static_cast<std::size_t>(counts.at("resources"));
  report.assets = static_cast<std::size_t>(counts.at("assets"));
  report.placements = static_cast<std::size_t>(counts.at("asset_placements"));
  report.locations = static_cast<std::size_t>(counts.at("storage_locations"));
}

} // namespace

std::string DatabaseRebuildReport::to_json() const {
  auto warnings = nlohmann::json::array();
  for (const auto& id : unread_projects)
    warnings.push_back("project " + id + " can't be read until its key is back");
  return nlohmann::json{
      {"ok", true},
      {"dry_run", dry_run},
      {"previous_health", previous_health},
      {"projects", projects},
      {"cards", cards},
      {"ai_threads", ai_threads},
      {"ai_messages", ai_messages},
      {"resources", resources},
      {"assets", assets},
      {"placements", placements},
      {"locations", locations},
      {"quarantined_cards", quarantined_cards},
      {"regenerated", {"card_tags", "full_text_search", "git_sync_status"}},
      {"reset", {"ai_run_history", "model_cooldowns", "transient_retry_state"}},
      {"warnings", std::move(warnings)},
      {"backup_path",
       backup_path.empty() ? nlohmann::json(nullptr) : nlohmann::json(path_to_utf8(backup_path))},
  }
      .dump(2);
}

DatabaseHealthResult inspect_database_health(const std::filesystem::path& path) {
  if (!std::filesystem::exists(path)) return {DatabaseHealth::Missing, "database file is absent"};
  sqlite3* db = nullptr;
  int open_rc = sqlite3_open_v2(path_to_utf8(path).c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
  // Apple's SQLite can't read a WAL database through a read-only handle if its -wal and -shm files
  // are missing, as when only holder.db was restored from a backup. A writable handle makes them.
  if (open_rc == SQLITE_OK &&
      sqlite3_exec(db, "PRAGMA schema_version;", nullptr, nullptr, nullptr) == SQLITE_CANTOPEN) {
    sqlite3_close(db);
    db = nullptr;
    open_rc = sqlite3_open_v2(path_to_utf8(path).c_str(), &db, SQLITE_OPEN_READWRITE, nullptr);
  }
  if (open_rc != SQLITE_OK) {
    const int code = db ? sqlite3_extended_errcode(db) : open_rc;
    const std::string message = db ? sqlite3_errmsg(db) : "sqlite open failed";
    if (db) sqlite3_close(db);
    const bool corrupt = code == SQLITE_CORRUPT || code == SQLITE_NOTADB;
    return {corrupt ? DatabaseHealth::Corrupt : DatabaseHealth::IoError, message};
  }
  sqlite3_stmt* stmt = nullptr;
  const int prepare_rc = sqlite3_prepare_v2(db, "PRAGMA quick_check;", -1, &stmt, nullptr);
  if (prepare_rc != SQLITE_OK) {
    const int code = sqlite3_extended_errcode(db);
    const std::string message = sqlite3_errmsg(db);
    sqlite3_close(db);
    // Apple SQLite can report a malformed database as generic SQLITE_ERROR here,
    // while newer SQLite versions normally use SQLITE_NOTADB. The statement is a
    // fixed, valid pragma, so a non-operational prepare failure means the database
    // itself cannot be interpreted and is safe to classify as corrupt.
    return {
        is_sqlite_corruption_failure(code) ? DatabaseHealth::Corrupt : DatabaseHealth::IoError,
        message,
    };
  }
  const int step_rc = sqlite3_step(stmt);
  const std::string result = step_rc == SQLITE_ROW && sqlite3_column_text(stmt, 0)
                                 ? reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
                                 : std::string();
  const int code = sqlite3_extended_errcode(db);
  const std::string message = sqlite3_errmsg(db);
  sqlite3_finalize(stmt);
  sqlite3_close(db);
  if (step_rc == SQLITE_ROW && result == "ok") return {DatabaseHealth::Healthy, "ok"};
  // Healthy, malformed, and open-I/O cases are covered. The remaining
  // quick_check step outcomes require a SQLite/storage fault on this internally
  // owned read-only handle, where tests have no safe injection seam. GCC also
  // assigns synthetic counters to the compound condition and aggregate end.
  if (!result.empty() || is_sqlite_corruption_failure(code) || // LCOV_EXCL_LINE
      is_sqlite_corruption_failure(step_rc)) { // LCOV_EXCL_LINE
    return {
        DatabaseHealth::Corrupt,
        // LCOV_EXCL_START
        !result.empty() ? result : (!message.empty() ? message : "quick_check failed"),
    };
    // LCOV_EXCL_STOP
  }
  return {
      DatabaseHealth::IoError,
      // LCOV_EXCL_START
      !message.empty() ? message : "quick_check could not complete"
  };
  // LCOV_EXCL_STOP
}

bool database_rebuild_is_ready(const std::filesystem::path& readiness_path) {
  if (!std::filesystem::is_regular_file(readiness_path)) return false;
  try {
    std::ifstream input(readiness_path, std::ios::binary);
    const auto body = nlohmann::json::parse(input);
    return body.value("version", 0) == kReadinessVersion &&
           body.value("durable_owner_generation", 0) == 1;
  } catch (const std::exception&) {
    return false;
  }
}

void mark_database_rebuild_ready(const std::filesystem::path& readiness_path) {
  std::filesystem::create_directories(readiness_path.parent_path());
  auto temporary = readiness_path;
  temporary += ".tmp" + unique_temp_suffix();
  {
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("failed to write database rebuild readiness marker");
    output << nlohmann::json{
        {"version", kReadinessVersion}, // LCOV_EXCL_LINE - GCC assigns no counter to this executed initializer.
        {"durable_owner_generation", 1} // LCOV_EXCL_LINE - GCC gives this initializer no counter.
    }.dump(2) << '\n';
    output.flush();
    if (!output) throw std::runtime_error("failed to flush database rebuild readiness marker");
  }
#ifndef _WIN32
  if (::chmod(temporary.c_str(), S_IRUSR | S_IWUSR) != 0) {
    // temporary was just created by this process in a writable directory.
    // LCOV_EXCL_START
    throw std::runtime_error("failed to restrict database rebuild readiness marker");
    // LCOV_EXCL_STOP
  }
#endif
  const auto ec = holder::core::replace_file(temporary, readiness_path);
  if (ec) {
    throw std::runtime_error(
        "failed to replace database rebuild readiness marker: " + ec.message()
    );
  }
}

// Reads quarantine_log_path's existing JSON array (best-effort -- a missing or unreadable log
// starts fresh rather than blocking the rebuild that's trying to report into it) and atomically
// rewrites it with new_entries appended. Entries accumulate across every rebuild that ever
// quarantines something, so a device's full quarantine history stays inspectable in one place.
void append_quarantine_log(
    const std::filesystem::path& quarantine_log_path,
    const nlohmann::json& new_entries
) {
  if (new_entries.empty()) return;
  nlohmann::json existing = nlohmann::json::array();
  if (std::filesystem::is_regular_file(quarantine_log_path)) {
    try {
      std::ifstream input(quarantine_log_path, std::ios::binary);
      auto parsed = nlohmann::json::parse(input);
      if (parsed.is_array()) existing = std::move(parsed);
    } catch (const std::exception&) {
      // A corrupt quarantine log must not itself block quarantining -- start a fresh one rather
      // than throw. The old (unparseable) file is overwritten below.
    } // LCOV_EXCL_LINE - gcov artefact: function exit is executed but never counted.
  }
  for (const auto& entry : new_entries)
    existing.push_back(entry);

  std::filesystem::create_directories(quarantine_log_path.parent_path());
  auto temporary = quarantine_log_path;
  temporary += ".tmp" + unique_temp_suffix();
  {
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("failed to write quarantine log");
    output << existing.dump(2) << '\n';
    output.flush();
    if (!output) throw std::runtime_error("failed to flush quarantine log");
  }
  const auto ec = holder::core::replace_file(temporary, quarantine_log_path);
  if (ec) {
    throw std::runtime_error("failed to replace quarantine log: " + ec.message());
  }
}

// A card whose durable file is genuinely missing (not the trash-path case above, which is
// resolved before this ever runs) is quarantined rather than treated as fatal: the row is
// removed from the projection, but every other card still opens normally. The caller
// decides when the audit's entries can be written to the quarantine log.
static nlohmann::json quarantine_cards_with_missing_files(Db& db) {
  sqlite3_stmt* card_stmt = nullptr;
  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT p.root_path, c.card_id, c.project_id, c.title, c.deleted_at FROM cards c "
          "JOIN projects p USING(project_id);",
          -1,
          &card_stmt,
          nullptr
      ) != SQLITE_OK) {
    throw std::runtime_error("prepare durable ownership audit failed for card");
  }
  std::vector<std::string> missing_ids;
  nlohmann::json log_entries = nlohmann::json::array();
  while (sqlite3_step(card_stmt) == SQLITE_ROW) {
    // GCC misses the path initializer counter; the durable ownership audit tests check
    // files beneath this root and quarantine only cards whose files are missing.
    // LCOV_EXCL_START
    const std::filesystem::path root = path_from_utf8(
        reinterpret_cast<const char*>(sqlite3_column_text(card_stmt, 0))
    );
    // LCOV_EXCL_STOP
    const std::string id = reinterpret_cast<const char*>(sqlite3_column_text(card_stmt, 1));
    const std::string project_id = reinterpret_cast<const char*>(sqlite3_column_text(card_stmt, 2));
    const auto* title_text = reinterpret_cast<const char*>(sqlite3_column_text(card_stmt, 3));
    const bool deleted = sqlite3_column_type(card_stmt, 4) != SQLITE_NULL;
    const auto rel = deleted ? holder::core::card_trash_rel_path(id)
                             : holder::core::card_rel_path(id);
    if (!std::filesystem::is_regular_file(root / rel)) {
      missing_ids.push_back(id);
      log_entries.push_back({
          {"card_id", id},
          {"project_id", project_id},
          {"title", title_text != nullptr ? std::string(title_text) : std::string()},
          {"was_trashed", deleted},
          {"quarantined_at",
           std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch()
           )
               .count()},
      });
    }
  }
  sqlite3_finalize(card_stmt);

  for (const auto& id : missing_ids) {
    sqlite3_stmt* delete_stmt = nullptr;
    if (sqlite3_prepare_v2(
            db.handle(),
            "DELETE FROM cards WHERE card_id = ?;",
            -1,
            &delete_stmt,
            nullptr
        ) != // LCOV_EXCL_START - SQLite prepare failure requires engine fault injection.
        SQLITE_OK) {
      throw std::runtime_error("prepare card quarantine delete failed");
    } // LCOV_EXCL_STOP
    sqlite3_bind_text(delete_stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(delete_stmt);
    sqlite3_finalize(delete_stmt);
    if (rc != SQLITE_DONE) throw std::runtime_error("card quarantine delete failed");
  }
  return log_entries;
}

static nlohmann::json audit_core_ownership(Db& db, bool include_identities) {
  // One waiting for its first pull gets these files from it.
  require_file_rows(
      db,
      "project metadata",
      "SELECT root_path, '.holder/privacy.json' FROM projects "
      "UNION ALL SELECT root_path, '.holder/project.json' FROM projects;",
      true
  );
  if (include_identities) {
    require_file_rows(
        db,
        "Identity or claim",
        "SELECT root_path, 'identities/' || substr(identity_id,1,2) || '/' || "
        "substr(identity_id,3,2) || '/' || identity_id || '.json' "
        "FROM identities JOIN projects USING(project_id) UNION ALL "
        "SELECT root_path, 'claims/' || substr(claim_id,1,2) || '/' || "
        "substr(claim_id,3,2) || '/' || claim_id || '.json' "
        "FROM claims JOIN projects USING(project_id);"
    );
  }
  // Cards are quarantined rather than audited-and-thrown -- see
  // quarantine_cards_with_missing_files's doc comment. This also folds in the trash-path fix: a
  // trashed card's stored rel_path is never updated to its post-trash location (CardStore::trash
  // moves the file to card_trash_rel_path() and CardRepo::soft_delete only touches
  // deleted_at/updated_at), so the expected path is always recomputed from card_id + deleted_at
  // rather than trusting the stored column -- the same way CardStore, Rebuilder, and the AI message
  // audit just below already do.
  auto quarantine_entries = quarantine_cards_with_missing_files(db);

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT p.root_path, m.message_id, m.deleted_at FROM ai_messages m "
          "JOIN ai_threads t ON t.thread_id=m.thread_id "
          "JOIN projects p ON p.project_id=t.project_id;",
          -1,
          &stmt,
          nullptr
      ) != SQLITE_OK) {
    throw std::runtime_error("prepare AI message ownership audit failed");
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const std::filesystem::path root = path_from_utf8(
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
    );
    const std::string id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    const bool deleted = sqlite3_column_type(stmt, 2) != SQLITE_NULL;
    const auto rel = deleted ? holder::core::ai_message_trash_rel_path(id)
                             : holder::core::ai_message_rel_path(id);
    if (!std::filesystem::is_regular_file(root / rel)) {
      sqlite3_finalize(stmt);
      throw std::runtime_error("AI message exists only in SQLite");
    }
  }
  sqlite3_finalize(stmt);

  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT p.root_path, t.thread_id FROM ai_threads t JOIN projects p USING(project_id);",
          -1,
          &stmt,
          nullptr
      ) != SQLITE_OK) {
    throw std::runtime_error("prepare AI thread ownership audit failed");
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const std::filesystem::path root = path_from_utf8(
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
    );
    const std::string id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    if (!std::filesystem::is_regular_file(root / holder::ai::ai_thread_manifest_rel_path(id))) {
      sqlite3_finalize(stmt);
      throw std::runtime_error("AI thread exists only in SQLite");
    }
  }
  sqlite3_finalize(stmt);

  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT p.root_path, r.resource_id FROM resources r JOIN projects p USING(project_id);",
          -1,
          &stmt,
          nullptr
      ) != SQLITE_OK) {
    throw std::runtime_error("prepare Resource ownership audit failed");
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const std::filesystem::path root = path_from_utf8(
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
    );
    const std::string id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    if (!std::filesystem::is_regular_file(root / holder::resource::resource_rel_path(id))) {
      sqlite3_finalize(stmt);
      throw std::runtime_error("Resource exists only in SQLite");
    }
  }
  sqlite3_finalize(stmt);

  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT p.root_path, l.location_id FROM storage_locations l "
          "JOIN projects p USING(project_id);",
          -1,
          &stmt,
          nullptr
      ) != SQLITE_OK) {
    throw std::runtime_error("prepare Location ownership audit failed");
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const std::filesystem::path root = path_from_utf8(
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))
    );
    const std::string id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    if (!std::filesystem::is_regular_file(root / holder::resource::location_rel_path(id))) {
      sqlite3_finalize(stmt);
      throw std::runtime_error("storage Location exists only in SQLite");
    }
  }
  sqlite3_finalize(stmt);
  return quarantine_entries;
}

std::size_t audit_core_durable_ownership(Db& db, const std::filesystem::path& quarantine_log_path) {
  Tx tx(db);
  const auto entries = audit_core_ownership(db, Migrations::read_schema_version(db) >= 21);
  append_quarantine_log(quarantine_log_path, entries);
  tx.commit();
  return entries.size();
}

DatabaseRebuildReport rebuild_database_projection(const DatabaseRebuildRequest& input) {
  auto request = input;
  request.project_roots = normalized_roots(std::move(request.project_roots));
  if (request.database_path.empty() || request.schema_sql.empty()) {
    throw std::invalid_argument("database path and schema SQL are required");
  }
  const auto health = inspect_database_health(request.database_path);
  if (health.health == DatabaseHealth::IoError) {
    throw std::runtime_error("database I/O failure is not safe to rebuild: " + health.detail);
  }
  const std::array source_files{
      request.database_path,
      with_suffix(request.database_path, "-wal"),
      with_suffix(request.database_path, "-shm"),
  };
  const bool orphan_sidecars = health.health == DatabaseHealth::Missing &&
                               (std::filesystem::exists(source_files[1]) ||
                                std::filesystem::exists(source_files[2]));
  const bool recovering = health.health == DatabaseHealth::Corrupt || orphan_sidecars ||
                          (health.health == DatabaseHealth::Missing &&
                           !request.project_roots.empty());
  if (recovering && !request.durable_ownership_ready) {
    throw std::runtime_error("database was preserved because durable ownership is not ready");
  }
  if (recovering) {
    for (const auto& [label, path] : request.required_authorities) {
      if (!std::filesystem::is_regular_file(path)) {
        throw std::runtime_error(
            "database recovery authority is missing its " + label + ": " + path_to_utf8(path)
        );
      }
    }
  }

  // Offline rebuild owns recovery until the replacement database is installed. Acquire the
  // project locks in normalized root order and keep the journals if any later step fails.
  struct LockedProject {
    std::shared_ptr<std::recursive_mutex> mutex;
    std::unique_lock<std::recursive_mutex> lock;
    holder::model::Project project;
    bool unread;
    bool pending;
    // A Home with cards that this device's own one has too. It is only listed until that one has
    // become part of it, as after a sync (home/FollowHome.h).
    bool waits_for_home = false;

    LockedProject(
        const std::filesystem::path& root,
        const std::optional<holder::model::Project>& known,
        bool has_no_key
    )
        : mutex(holder::git::repo_mutex_for(root)),
          lock(*mutex),
          project(known ? *known : holder::project::read_project_manifest(root)),
          unread(has_no_key),
          // An interrupted change is settled when the project is read.
          pending(!unread && holder::card::CardMutation::pending(root)) {}
  };
  // Each key is asked for once, so a keyring that locks halfway doesn't matter.
  const holder::privacy::ProjectKeyScope keys;
  // A project that hasn't had its first pull, and what is known of it: the old database's record,
  // which the person may have changed since importing it, or what the import kept.
  const auto known_import = [&](const std::filesystem::path& root) {
    auto known = holder::project::waiting_import(root);
    if (health.health != DatabaseHealth::Healthy) return known;
    Db old_db;
    old_db.open(request.database_path);
    for (auto& listed : holder::project::ProjectRepo(old_db).list())
      if (path_from_utf8(listed.root_path).lexically_normal() == root.lexically_normal() ||
          (known && known->project_id == listed.project_id)) {
        known = std::move(listed);
        known->root_path = path_to_utf8(root);
        break;
      }
    return known;
  };
  // A project whose key is missing, or in a keyring that can't be used now, mustn't keep the others
  // closed. What a current database still has of it is more than its files can say without the key,
  // so that is kept instead.
  const auto unreadable = [&](const std::filesystem::path& root
                          ) -> std::optional<holder::model::Project> {
    try {
      (void)holder::project::read_project_manifest(root);
      return std::nullopt;
    } catch (const holder::privacy::PrivacyError& error) {
      if (error.code() != holder::privacy::PrivacyErrorCode::KeyMaterialMissing &&
          error.code() != holder::privacy::PrivacyErrorCode::KeyringUnavailable)
        throw;
      auto project = holder::project::describe_without_key(root);
      if (health.health == DatabaseHealth::Healthy) {
        Db old_db;
        old_db.open(request.database_path);
        if (Migrations::read_schema_version(old_db) >= request.expected_schema_version) throw;
        if (auto listed = holder::project::ProjectRepo(old_db).get(project.project_id)) {
          listed->root_path = project.root_path;
          project = std::move(*listed);
        }
      }
      spdlog::error(
          "Project {} can't be read without its key: {}",
          project.project_id,
          error.what()
      );
      return project;
    }
  };
  std::vector<LockedProject> projects;
  std::set<std::string> project_ids;
  std::vector<std::string> waiting_ids;
  for (const auto& root : request.project_roots) {
    if (!std::filesystem::is_directory(root)) {
      throw std::runtime_error("registered project root is unavailable: " + path_to_utf8(root));
    }
    std::optional<holder::model::Project> waiting;
    if (std::filesystem::exists(root / holder::project::kPendingRecoveryPath)) {
      // Its files don't say what it is yet. Home's list does, and opens it again in this folder
      // (home/ProjectList.h). One that can't sync mustn't keep every other project closed.
      if (auto id = holder::project::pending_recovery_id(root); !id.empty()) {
        waiting_ids.push_back(std::move(id));
        continue;
      }
      waiting = known_import(root);
      if (!waiting) {
        // The import itself was interrupted. Importing the file again starts afresh.
        spdlog::error(
            "Nothing says what project is waiting in {}, so it's left out",
            path_to_utf8(root)
        );
        continue;
      }
    }
    const auto without_key = waiting ? std::nullopt : unreadable(root);
    const auto& item =
        projects.emplace_back(root, without_key ? without_key : waiting, without_key.has_value());
    if (request.dry_run && item.pending) {
      throw std::runtime_error(
          "project has an interrupted card change to recover: " + path_to_utf8(root)
      );
    }
    if (!project_ids.insert(item.project.project_id).second) {
      throw std::runtime_error(
          "duplicate project_id in discovered roots: " + item.project.project_id
      );
    }
  }
  const auto own = std::ranges::find_if(projects, [](const auto& item) {
    return !item.unread && holder::home::is_home(item.project);
  });
  if (own != projects.end())
    for (auto& item : projects)
      item.waits_for_home = !item.unread &&
                            holder::home::waits_for_own_home(item.project, own->project);
  holder::core::RealFs files;
  for (const auto& item : projects) {
    if (item.pending)
      holder::card::CardMutation::recover_files(files, path_from_utf8(item.project.root_path));
  }

  const auto quarantine_log_path = request.database_path.parent_path() / "quarantined-cards.json";
  std::map<std::string, long long> old_counts;
  // A pre-v21 database cannot tell us how many people a newer checkout contains.
  bool compare_identities = true;
  auto quarantine_entries = nlohmann::json::array();
  if (health.health == DatabaseHealth::Healthy) {
    Db old_db;
    old_db.open(request.database_path);
    // Count the source after a prospective quarantine, then roll back. Keep
    // the original rows available in the active database and in any backup.
    Tx preview(old_db);
    for (const auto& id : waiting_ids)
      holder::project::ProjectRepo(old_db).remove(id);
    for (const auto& item : projects) {
      if (!item.unread) continue;
      holder::project::ProjectRepo(old_db).remove(item.project.project_id);
      holder::project::ProjectRepo(old_db).create(item.project);
    }
    compare_identities = Migrations::read_schema_version(old_db) >= 21;
    quarantine_entries = audit_core_ownership(old_db, compare_identities);
    // A committed save may have added records since SQLite last committed. First audit every
    // old row above, then count the settled files in this rollback-only preview.
    if (compare_identities) {
      for (const auto& item : projects) {
        if (item.unread) continue;
        if (item.pending || holder::identity::needs_identity_index(old_db, item.project))
          holder::identity::rebuild_identities(old_db, files, item.project);
      }
    }
    if (request.hooks.audit_existing) request.hooks.audit_existing(old_db);
    old_counts = durable_counts(old_db, compare_identities);
  }

  DatabaseRebuildReport report;
  report.dry_run = request.dry_run;
  report.previous_health = health_name(health.health);
  report.quarantined_cards = quarantine_entries.size();
  for (const auto& item : projects)
    if (item.unread) report.unread_projects.push_back(item.project.project_id);
  auto temporary = request.database_path;
  temporary += ".rebuild.tmp";
  // The caller has the profile to itself, so anything here was left by a rebuild that was killed.
  // It holds nothing of its own. A leftover journal has to go too: SQLite would apply it to the
  // new database.
  for (const auto* suffix : {"-journal", "-wal", "-shm", ""}) {
    const auto leftover = with_suffix(temporary, suffix);
    std::error_code ec;
    if (std::filesystem::remove(leftover, ec))
      spdlog::warn("Removed {}, left by an interrupted rebuild", path_to_utf8(leftover));
    if (ec) {
      throw std::runtime_error(
          "cannot remove a leftover rebuild file: " + path_to_utf8(leftover) + ": " + ec.message()
      );
    }
  }

  std::map<std::string, long long> new_counts;
  try {
    Db rebuilt;
    rebuilt.open(temporary);
    // Rebuild is an offline, single-connection operation. Using a rollback
    // journal ensures the finished database is one self-contained file before
    // the atomic rename. In particular, Apple SQLite may persist empty WAL/SHM
    // sidecars after the final connection closes.
    use_delete_journal_for_rebuild(rebuilt);
    {
      // Avoid a separate disk flush for each schema statement in rollback journal mode.
      Tx schema(rebuilt);
      rebuilt.exec(request.schema_sql);
      schema.commit();
    }
    if (request.hooks.restore_before_projects) request.hooks.restore_before_projects(rebuilt);
    holder::index::FtsIndexer fts(rebuilt);
    holder::project::ProjectRepo registry(rebuilt);
    holder::store::Rebuilder rebuilder(rebuilt, &fts, &files, true);
    for (const auto& item : projects) {
      Tx tx(rebuilt);
      registry.create(item.project);
      if (!item.unread && !item.waits_for_home)
        rebuilder.rebuild_project_in_transaction(item.project);
      tx.commit();
    }
    if (request.hooks.restore_project) {
      for (const auto& item : projects)
        if (!item.unread) request.hooks.restore_project(rebuilt, item.project);
    }
    if (request.hooks.restore_after_projects) request.hooks.restore_after_projects(rebuilt);
    validate_database(rebuilt, request.expected_schema_version);
    if (request.hooks.validate_rebuilt) request.hooks.validate_rebuilt(rebuilt);
    new_counts = durable_counts(rebuilt, compare_identities);
    if (!old_counts.empty() && old_counts != new_counts) {
      throw std::runtime_error("rebuilt database durable object counts do not match source database"
      );
    }
    rebuilt.close();
    remove_rebuild_sidecars(temporary);
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    std::filesystem::remove(with_suffix(temporary, "-wal"), ignored);
    std::filesystem::remove(with_suffix(temporary, "-shm"), ignored);
    throw;
  }
  populate_report(report, new_counts);
  if (request.dry_run) {
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    std::filesystem::remove(with_suffix(temporary, "-wal"), ignored);
    std::filesystem::remove(with_suffix(temporary, "-shm"), ignored);
    return report;
  }

  // Before the database that needs it.
  for (const auto& item : projects)
    if (item.unread) holder::project::mark_unread(path_from_utf8(item.project.root_path));

  std::filesystem::path backup_dir;
  const std::array backup_names{"holder.db", "holder.db-wal", "holder.db-shm"};
  std::array<bool, backup_names.size()> moved{};
  bool installed = false;
  try {
    if (health.health != DatabaseHealth::Missing || orphan_sidecars) {
      backup_dir = unique_backup_dir(request.backup_root, health.health != DatabaseHealth::Healthy);
      std::filesystem::create_directories(backup_dir);
      for (std::size_t i = 0; i < source_files.size(); ++i) {
        if (std::filesystem::exists(source_files[i])) {
          std::filesystem::rename(source_files[i], backup_dir / backup_names[i]);
          moved[i] = true;
        }
      }
    }
    std::filesystem::rename(temporary, request.database_path);
    installed = true;
    sync_directory(request.database_path.parent_path());
    const auto final_health = inspect_database_health(request.database_path);
    if (final_health.health != DatabaseHealth::Healthy) {
      // The same file was fully validated immediately before an atomic rename;
      // only external mutation/storage failure can invalidate it here.
      // LCOV_EXCL_START
      throw std::runtime_error(
          "replacement database failed final health check: " + final_health.detail
      );
      // LCOV_EXCL_STOP
    }
    append_quarantine_log(quarantine_log_path, quarantine_entries);
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    if (installed) std::filesystem::remove(request.database_path);
    // Restore sidecars first so the original database is the last file put back.
    for (std::size_t i = source_files.size(); i > 0; --i) {
      const auto index = i - 1;
      if (moved[index]) {
        std::filesystem::rename(backup_dir / backup_names[index], source_files[index]);
      }
    }
    throw;
  }
  for (const auto& item : projects) {
    if (item.pending)
      holder::card::CardMutation::finish_recovery(files, path_from_utf8(item.project.root_path));
    if (!item.unread) holder::project::clear_unread(path_from_utf8(item.project.root_path));
  }
  report.backup_path = backup_dir;
  return report;
}

} // namespace holder::platform
