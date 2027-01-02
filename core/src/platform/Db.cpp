#include "platform/Db.h"

#include "platform/PathText.h"

#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace holder::platform {
namespace {

// LCOV_EXCL_START
bool should_retry_open_pragma(int rc, int attempt, int max_attempts) {
  return (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) && attempt + 1 < max_attempts;
}

std::string open_pragma_error_message(sqlite3* db, const std::string& msg, int rc) {
  std::string full = "sqlite exec failed: " + msg + " (rc=" + std::to_string(rc) + ")";
  if (db) {
    full += ": ";
    full += sqlite3_errmsg(db);
  }
  return full;
}
// LCOV_EXCL_STOP

void exec_open_pragma(sqlite3* db, const std::string& sql) {
  constexpr int kMaxAttempts = 50;
  constexpr auto kRetryDelay = std::chrono::milliseconds(10);

  for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
    char* err = nullptr;
    const int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err);
    if (rc == SQLITE_OK) {
      return;
    }

    std::string msg = err ? err : "unknown sqlite error"; // LCOV_EXCL_LINE
    sqlite3_free(err); // LCOV_EXCL_LINE

    if (should_retry_open_pragma(rc, attempt, kMaxAttempts)) { // LCOV_EXCL_LINE
      std::this_thread::sleep_for(kRetryDelay); // LCOV_EXCL_LINE
      continue; // LCOV_EXCL_LINE
    }

    throw std::runtime_error(open_pragma_error_message(db, msg, rc)); // LCOV_EXCL_LINE
  } // LCOV_EXCL_LINE
}

// SQLite passes the extended result code. For corruption, the message also names the line in
// sqlite3.c that detected it.
void trace_sqlite_log(void*, int extended, const char* message) {
  std::fprintf(
      stderr,
      "Holder SQLite log: primary=%d extended=%d: %s\n",
      extended & 0xff,
      extended,
      message
  );
}

void start_sqlite_trace() {
  static std::once_flag started;
  std::call_once(started, [] {
    const int rc = sqlite3_config(SQLITE_CONFIG_LOG, trace_sqlite_log, nullptr);
    std::fprintf(
        stderr,
        "Holder SQLite version=%s source=%s log_config=%d\n",
        sqlite3_libversion(),
        sqlite3_sourceid(),
        rc
    );
    for (int i = 0; const char* option = sqlite3_compileoption_get(i); ++i) {
      std::fprintf(stderr, "Holder SQLite compile option: %s\n", option);
    }
  });
}

} // namespace

bool sqlite_trace_enabled() { return std::getenv("HOLDER_SQLITE_TRACE") != nullptr; }

Db::~Db() { close(); }

Db::Db(Db&& other) noexcept {
  db_ = other.db_;
  path_ = std::move(other.path_);
  other.db_ = nullptr;
}

Db& Db::operator=(Db&& other) noexcept {
  if (this != &other) {
    close();
    db_ = other.db_;
    path_ = std::move(other.path_);
    other.db_ = nullptr;
  }
  return *this;
}

void Db::throw_sqlite(const std::string& what, int rc, sqlite3* db) {
  std::string msg = what + " (rc=" + std::to_string(rc) + ")";
  if (db) {
    msg += ": ";
    msg += sqlite3_errmsg(db);
  }
  throw std::runtime_error(msg);
}

void Db::open(const std::filesystem::path& path, DbOpen mode) {
  if (db_) close();

  const bool trace = sqlite_trace_enabled();
  if (trace) start_sqlite_trace();

  path_ = path;
  int rc = sqlite3_open_v2(
      path_to_utf8(path).c_str(),
      &db_,
      SQLITE_OPEN_READWRITE | (mode == DbOpen::CreateIfMissing ? SQLITE_OPEN_CREATE : 0),
      nullptr
  );

  if (rc != SQLITE_OK) {
    // db_ may be non-null even on failure
    throw_sqlite("sqlite open failed: " + path_to_utf8(path), rc, db_);
  }

  if (sqlite3_busy_timeout(db_, 5000) != SQLITE_OK) {
    throw_sqlite("sqlite busy_timeout failed", sqlite3_errcode(db_), db_); // LCOV_EXCL_LINE
  }

  // Sensible defaults for a local app DB.
  exec_open_pragma(db_, "PRAGMA foreign_keys = ON;");
  exec_open_pragma(db_, "PRAGMA journal_mode = WAL;");
  exec_open_pragma(db_, "PRAGMA synchronous = NORMAL;");
  if (trace) {
    std::fprintf(
        stderr,
        "Holder SQLite db=%" PRIxPTR " opened\n",
        reinterpret_cast<std::uintptr_t>(db_)
    );
  }
}

void Db::close() {
  if (db_) {
    const bool trace = sqlite_trace_enabled();
    const auto identity = reinterpret_cast<std::uintptr_t>(db_);
    int outstanding = 0;
    if (trace) {
      // This includes statements cached by full-text search, which sqlite3_close releases itself.
      // Core left one of its own open only if close returns SQLITE_BUSY (5).
      for (auto* stmt = sqlite3_next_stmt(db_, nullptr); stmt;
           stmt = sqlite3_next_stmt(db_, stmt)) {
        ++outstanding;
      }
    }
    const int rc = sqlite3_close(db_);
    if (trace) {
      std::fprintf(
          stderr,
          "Holder SQLite db=%" PRIxPTR " close=%d outstanding_statements=%d\n",
          identity,
          rc,
          outstanding
      );
    }
    db_ = nullptr;
  }
}

void Db::exec(const std::string& sql) {
  char* err = nullptr;
  int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    std::string msg = err ? err : "unknown sqlite error";
    sqlite3_free(err);
    throw_sqlite("sqlite exec failed: " + msg, rc, db_);
  } // LCOV_EXCL_LINE
}

} // namespace holder::platform
