#include "platform/Tx.h"

#include <sqlite3.h>

namespace holder::platform {

Tx::Tx(Db& db)
    : Tx(db, Mode::Write) {}

Tx::Tx(Db& db, Mode mode)
    : db_(db) {
  sqlite3* handle = db_.handle();
  const bool outside = handle != nullptr && sqlite3_get_autocommit(handle) != 0;
  try {
    db_.exec(mode == Mode::Read ? "BEGIN DEFERRED;" : "BEGIN IMMEDIATE;");
  } catch (...) {
    // An interrupted BEGIN can fail with its transaction open; never one it did not start.
    if (outside && sqlite3_get_autocommit(handle) == 0) {
      try {
        db_.exec("ROLLBACK;");
      } catch (...) {
        const bool rollback_ignored = true;
        (void)rollback_ignored;
      }
    }
    throw;
  }
}

Tx::~Tx() {
  if (!committed_) {
    try {
      db_.exec("ROLLBACK;");
    } catch (...) {
      const bool rollback_ignored = true;
      (void)rollback_ignored;
    }
  }
}

void Tx::commit() {
  db_.exec("COMMIT;");
  committed_ = true;
}

} // namespace holder::platform
