#include "api/McpCreation.h"

#include "platform/Tx.h"

#include <openssl/sha.h>

#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace holder::api::mcp {
namespace {

using nlohmann::json;

std::string digest(const json& value) {
  const auto text = value.dump();
  std::array<unsigned char, SHA256_DIGEST_LENGTH> bytes{};
  if (SHA256(reinterpret_cast<const unsigned char*>(text.data()), text.size(), bytes.data()) ==
      nullptr) {
    throw std::runtime_error("Could not hash the MCP creation request.");
  }
  std::string hex;
  hex.reserve(bytes.size() * 2);
  constexpr auto digits = "0123456789abcdef";
  for (const auto byte : bytes) {
    hex += digits[byte >> 4];
    hex += digits[byte & 15];
  }
  return hex;
}

class Statement {
 public:
  Statement(sqlite3* db, const char* sql) {
    sqlite3_stmt* stmt = nullptr;
    check(sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr), SQLITE_OK);
    stmt_.reset(stmt);
  }

  void bind(int index, const std::string& value) {
    check(sqlite3_bind_text(stmt_.get(), index, value.c_str(), -1, SQLITE_TRANSIENT), SQLITE_OK);
  }

  void step(int expected) { check(sqlite3_step(stmt_.get()), expected); }
  bool found() {
    const int code = sqlite3_step(stmt_.get());
    if (code == SQLITE_DONE) return false;
    check(code, SQLITE_ROW);
    return true;
  }

  std::optional<std::string> text(int index) const {
    const auto* value = sqlite3_column_text(stmt_.get(), index);
    if (!value) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(value));
  }

 private:
  static void check(int code, int expected) {
    if (code != expected) throw std::runtime_error("MCP creation ledger is unavailable.");
  }

  std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt_{nullptr, sqlite3_finalize};
};

struct CachedResult {
  std::filesystem::path ledger;
  std::string key;
  json result;
};

std::mutex cache_mutex;
std::deque<CachedResult> cache;
constexpr std::size_t cache_limit = 32;

} // namespace

Creation::Creation(
    const std::filesystem::path& ledger,
    std::string_view agent,
    std::string_view project,
    std::string_view tool,
    std::string_view key,
    const json& arguments,
    Mode mode
)
    : key_(digest(json::array({agent, project, tool, key}))) {
  const auto request = digest(arguments);
  db_.open(ledger);
  db_.exec("PRAGMA synchronous = FULL");
  db_.exec(
      "CREATE TABLE IF NOT EXISTS creations (key TEXT PRIMARY KEY, request TEXT NOT NULL, receipt TEXT)"
  );
  if (mode == Mode::Reserve) {
    Statement insert(db_.handle(), "INSERT OR IGNORE INTO creations (key, request) VALUES (?, ?)");
    insert.bind(1, key_);
    insert.bind(2, request);
    insert.step(SQLITE_DONE);
    if (sqlite3_changes(db_.handle()) == 1) return;
  }

  Statement lookup(db_.handle(), "SELECT request, receipt FROM creations WHERE key = ?");
  lookup.bind(1, key_);
  if (!lookup.found()) {
    if (mode == Mode::Lookup) return;
    throw std::invalid_argument("No approved creation was found.");
  }
  if (lookup.text(0) != request)
    throw std::invalid_argument("The idempotency key was already used with different arguments.");
  const auto receipt = lookup.text(1);
  if (!receipt)
    throw std::invalid_argument(
        "Creation is in progress or its outcome is uncertain. Check the project before using a new key."
    );

  const std::lock_guard lock(cache_mutex);
  const auto found = std::find_if(cache.begin(), cache.end(), [&](const auto& item) {
    return item.ledger == ledger && item.key == key_;
  });
  previous_ = found == cache.end() ? json{{"receipt", json::parse(*receipt)}} : found->result;
}

void Creation::release_unused() {
  Statement erase(db_.handle(), "DELETE FROM creations WHERE key = ?");
  erase.bind(1, key_);
  erase.step(SQLITE_DONE);
}

void Creation::checkpoint(const json& receipt) {
  Statement update(db_.handle(), "UPDATE creations SET receipt = ? WHERE key = ?");
  update.bind(1, receipt.dump());
  update.bind(2, key_);
  update.step(SQLITE_DONE);
}

const char* Creation::assignment_tool(const json& receipt) {
  if (receipt.contains("summary_parent")) return "delegate_summaries";
  if (receipt.contains("link_target")) return "delegate_links";
  return receipt.contains("delegation") ? "delegate_tags" : "plan";
}

Creation::Creation(
    const std::filesystem::path& ledger,
    const std::string& project,
    const std::string& id
) {
  if (!std::filesystem::exists(ledger)) throw std::invalid_argument("Assignment unavailable.");
  db_.open(ledger, holder::platform::DbOpen::ExistingOnly);
  db_.exec("PRAGMA synchronous = FULL");
  Statement lookup(
      db_.handle(),
      "SELECT c.key, c.receipt FROM assignments a JOIN creations c ON c.key=a.creation "
      "WHERE a.project=? AND a.id=?"
  );
  lookup.bind(1, project);
  lookup.bind(2, id);
  if (!lookup.found()) throw std::invalid_argument("Assignment unavailable.");
  const auto receipt = json::parse(lookup.text(1).value_or(""), nullptr, false);
  if (!receipt.is_object() || receipt.value("project_id", "") != project ||
      receipt.value("assignment_id", "") != id)
    throw std::invalid_argument("Assignment record unavailable.");
  key_ = lookup.text(0).value();
  const auto* tool = assignment_tool(receipt);
  if (key_ != digest(json::array({"holder", project, tool, receipt.at("run_id")})))
    throw std::invalid_argument("Assignment record unavailable.");
  previous_ = json{{"receipt", receipt}};
}

void Creation::start_assignment(
    const std::string& project,
    const std::string& id,
    const json& receipt
) {
  holder::platform::Tx tx(db_);
  db_.exec("CREATE TABLE IF NOT EXISTS assignments (sequence INTEGER PRIMARY KEY, "
           "project TEXT NOT NULL, id TEXT UNIQUE NOT NULL, creation TEXT UNIQUE NOT NULL)");
  db_.exec("CREATE INDEX IF NOT EXISTS assignment_order ON assignments(project, sequence)");
  Statement insert(db_.handle(), "INSERT INTO assignments(project, id, creation) VALUES (?,?,?)");
  insert.bind(1, project);
  insert.bind(2, id);
  insert.bind(3, key_);
  insert.step(SQLITE_DONE);
  checkpoint(receipt);
  tx.commit();
}

std::vector<Creation::Assignment> Creation::assignments(
    const std::filesystem::path& ledger,
    const std::string& project,
    const std::string& cursor
) {
  if (!std::filesystem::exists(ledger)) return {};
  holder::platform::Db db;
  db.open(ledger, holder::platform::DbOpen::ExistingOnly);
  Statement available(
      db.handle(),
      "SELECT 1 FROM sqlite_master WHERE type='table' AND name='assignments'"
  );
  if (!available.found()) return {}; // Older approval ledgers have no Git save IDs.
  Statement rows(
      db.handle(),
      "SELECT a.id, c.receipt FROM assignments a LEFT JOIN creations c ON c.key=a.creation "
      "WHERE a.project=?1 AND (?2='' OR a.sequence < "
      "(SELECT sequence FROM assignments WHERE project=?1 AND id=?2)) "
      "ORDER BY a.sequence DESC LIMIT 21"
  );
  rows.bind(1, project);
  rows.bind(2, cursor);
  std::vector<Assignment> result;
  while (rows.found()) {
    result.emplace_back(
        rows.text(0).value(),
        json::parse(rows.text(1).value_or(""), nullptr, false)
    );
  }
  return result;
}

void Creation::complete(
    const json& result,
    std::span<const std::string_view> receipt_fields,
    std::size_t result_size_limit
) {
  const auto& data = result.at("data");
  json receipt = json::object();
  for (const auto field : receipt_fields) {
    const std::string key(field);
    receipt[key] = data.at(key);
  }
  checkpoint(receipt);

  if (result.dump().size() <= result_size_limit) {
    const std::lock_guard lock(cache_mutex);
    if (cache.size() == cache_limit) cache.pop_front();
    cache.push_back({db_.path(), key_, result});
  }
}

} // namespace holder::api::mcp
