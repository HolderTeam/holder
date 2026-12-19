#include "text/Tokenize.h"

#include "text/Unicode.h"

#include <sqlite3.h>

#include <climits>
#include <memory>
#include <stdexcept>
#include <string>

namespace holder::text {
namespace {

// FTS5 lends its tokenizers through a connection, so each thread keeps a private in-memory one.
class IndexTokenizer {
 public:
  IndexTokenizer() {
    sqlite3* db = nullptr;
    const auto opened =
        sqlite3_open_v2(":memory:", &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    db_.reset(db);
    if (opened != SQLITE_OK) fail("open an in-memory database");
    fts5_api* api = nullptr;
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_.get(), "SELECT fts5(?1)", -1, &statement, nullptr) != SQLITE_OK)
      fail("reach FTS5");
    sqlite3_bind_pointer(statement, 1, static_cast<void*>(&api), "fts5_api_ptr", nullptr);
    sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (api == nullptr) fail("reach FTS5");

    // kIndexTokenizer names the tokenizer and passes it no arguments.
    const std::string name(kIndexTokenizer);
    void* user_data = nullptr;
    if (api->xFindTokenizer(api, name.c_str(), &user_data, &methods_) != SQLITE_OK)
      fail("find the index tokenizer");
    if (methods_.xCreate(user_data, nullptr, 0, &tokenizer_) != SQLITE_OK)
      fail("create the index tokenizer");
  }

  IndexTokenizer(const IndexTokenizer&) = delete;
  IndexTokenizer& operator=(const IndexTokenizer&) = delete;

  ~IndexTokenizer() {
    if (tokenizer_ != nullptr) methods_.xDelete(tokenizer_);
  }

  std::vector<IndexToken> tokens(std::string_view text) {
    if (text.size() > static_cast<std::size_t>(INT_MAX))
      throw std::length_error("Text is too long for SQLite's tokenizer.");
    std::vector<IndexToken> out;
    const auto status = methods_.xTokenize(
        tokenizer_,
        &out,
        FTS5_TOKENIZE_DOCUMENT,
        text.data(),
        static_cast<int>(text.size()),
        [](void* context, int, const char* token, int size, int start, int end) {
          static_cast<std::vector<IndexToken>*>(context)->push_back(
              {static_cast<std::size_t>(start),
               static_cast<std::size_t>(end),
               utf8_prefix({token, static_cast<std::size_t>(size)}, kIndexMaxTermBytes)}
          );
          return SQLITE_OK;
        }
    );
    if (status != SQLITE_OK) fail("tokenize text");
    return out;
  }

 private:
  [[noreturn]] void fail(const char* what) const {
    throw std::runtime_error(std::string("Could not ") + what + ": " + sqlite3_errmsg(db_.get()));
  }

  struct Close {
    void operator()(sqlite3* db) const { sqlite3_close(db); }
  };
  std::unique_ptr<sqlite3, Close> db_;
  fts5_tokenizer methods_{};
  Fts5Tokenizer* tokenizer_ = nullptr;
};

} // namespace

std::vector<IndexToken> index_tokens(std::string_view text) {
  thread_local IndexTokenizer tokenizer;
  return tokenizer.tokens(text);
}

} // namespace holder::text
