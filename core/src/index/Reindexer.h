#pragma once

#include "index/FtsIndexer.h"
#include "platform/Db.h"
#include "platform/Fs.h"

namespace holder::index {

class Reindexer {
 public:
  // [fs] reads card files; null uses the real file system.
  explicit Reindexer(holder::platform::Db& db, holder::core::Fs* fs = nullptr);

  // Full reindex into the FTS tables: card bodies from their files, the rest from the DB.
  void run();

 private:
  holder::platform::Db& db_;
  holder::core::Fs* fs_;
};

} // namespace holder::index
