#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "text/Tokenize.h"
#include <holder/holder_api.h>

#include <sqlite3.h>

#include <fstream>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {
using namespace holder::contract;

std::vector<std::string> normalized(const Tokenization& result) {
  std::vector<std::string> out;
  for (const auto& token : result.tokens)
    out.push_back(token.normalized);
  return out;
}

// The terms SQLite's search index stores for text, in input order.
std::vector<std::string> indexed_terms(const std::string& text) {
  sqlite3* db = nullptr;
  REQUIRE(sqlite3_open(":memory:", &db) == SQLITE_OK);
  const auto create = "CREATE VIRTUAL TABLE t USING fts5(x, tokenize = '" +
                      std::string(holder::text::kIndexTokenizer) +
                      "'); CREATE VIRTUAL TABLE v USING fts5vocab(t, 'instance');";
  REQUIRE(sqlite3_exec(db, create.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_stmt* insert = nullptr;
  REQUIRE(sqlite3_prepare_v2(db, "INSERT INTO t VALUES (?1)", -1, &insert, nullptr) == SQLITE_OK);
  sqlite3_bind_text(insert, 1, text.c_str(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
  REQUIRE(sqlite3_step(insert) == SQLITE_DONE);
  sqlite3_finalize(insert);
  std::vector<std::string> terms;
  sqlite3_stmt* select = nullptr;
  REQUIRE(
      sqlite3_prepare_v2(db, "SELECT term FROM v ORDER BY offset", -1, &select, nullptr) ==
      SQLITE_OK
  );
  while (sqlite3_step(select) == SQLITE_ROW)
    terms.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(select, 0)));
  sqlite3_finalize(select);
  sqlite3_close(db);
  return terms;
}

} // namespace

TEST_CASE("The index scheme gives UTF-8 spans and the search index's terms", "[text]") {
  const std::string text = "Café Straße, NAÏVE 3.5!";
  const auto result = tokenize({text, std::nullopt, TokenizeRequestScheme::Index});
  CHECK(result.scheme == TokenizationScheme::Index);
  CHECK_FALSE(result.language.has_value());
  CHECK(normalized(result) == std::vector<std::string>{"cafe", "straße", "naive", "3", "5"});
  REQUIRE(result.tokens.size() == 5);
  CHECK(result.tokens[0].start == 0);
  CHECK(result.tokens[0].end == 5); // "é" is two bytes.
  CHECK(result.tokens[0].text == "Café");
  CHECK(result.tokens[1].start == 6);
  CHECK(result.tokens[1].text == "Straße");
  for (const auto& token : result.tokens)
    CHECK(text.substr(token.start, token.end - token.start) == token.text);
}

TEST_CASE("The index scheme matches what SQLite stores in a search table", "[text]") {
  for (const std::string text :
       {"Café Straße, NAÏVE 3.5!",
        "ſoleil œuvre ﬁn",
        "日本語 text",
        "x²  ＡＢＣ",
        "don't e.g. user@example.com",
        "😀 emoji—dash",
        ""}) {
    CAPTURE(text);
    CHECK(
        normalized(tokenize({text, std::nullopt, TokenizeRequestScheme::Index})) ==
        indexed_terms(text)
    );
  }
}

TEST_CASE("The index scheme keeps whole characters of a term search shortens", "[text]") {
  const std::string ascii(40000, 'a');
  const auto long_ascii = tokenize({ascii, std::nullopt, TokenizeRequestScheme::Index});
  REQUIRE(long_ascii.tokens.size() == 1);
  CHECK(long_ascii.tokens[0].normalized == indexed_terms(ascii).at(0));
  CHECK(long_ascii.tokens[0].normalized.size() == 32768);
  CHECK(long_ascii.tokens[0].text == ascii);

  // One ASCII letter, then two-byte letters, so search's cut falls inside a character.
  std::string cyrillic = "a";
  for (int i = 0; i < 20000; ++i)
    cyrillic += "ж";
  const auto long_cyrillic = tokenize({cyrillic, std::nullopt, TokenizeRequestScheme::Index});
  REQUIRE(long_cyrillic.tokens.size() == 1);
  const auto& term = long_cyrillic.tokens[0].normalized;
  CHECK(term.size() == 32767);
  CHECK(indexed_terms(cyrillic).at(0).starts_with(term));
  CHECK(long_cyrillic.tokens[0].end == static_cast<std::int32_t>(cyrillic.size()));
}

TEST_CASE("The index scheme ignores the language and reports none", "[text]") {
  const auto result = tokenize({"Généralement", "fr", TokenizeRequestScheme::Index});
  CHECK_FALSE(result.language.has_value());
  CHECK(normalized(result) == std::vector<std::string>{"generalement"});
}

TEST_CASE("The segments scheme gives every token with its kind, folding words", "[text]") {
  const auto result = tokenize(
      {"Straße RUNNING runs, 3.5. Then", "en", TokenizeRequestScheme::Segments}
  );
  CHECK(result.scheme == TokenizationScheme::Segments);
  CHECK(result.language == "en");
  CHECK(result.segmenter == "utf8proc");
  CHECK(result.version == 3);
  CHECK_FALSE(result.unicode_version.empty());
  CHECK(
      normalized(result) ==
      std::vector<std::string>{"strasse", "running", "runs", ",", "3.5", ".", "then"}
  );
  std::vector<TokenKind> kinds;
  for (const auto& token : result.tokens)
    kinds.push_back(token.kind);
  CHECK(
      kinds ==
      std::vector<TokenKind>{
          TokenKind::Word,
          TokenKind::Word,
          TokenKind::Word,
          TokenKind::Punctuation,
          TokenKind::Number,
          TokenKind::Punctuation,
          TokenKind::Word
      }
  );
  CHECK(result.tokens[2].text == "runs");
  CHECK(result.tokens[2].start == 16);
  REQUIRE(result.sentences);
  CHECK(result.sentences->size() == 2);
  // It reports the language it was given, even one no stemmer knows, and null for none.
  const auto unknown = tokenize({"a", "xx", TokenizeRequestScheme::Segments});
  CHECK(unknown.language == "xx");
  CHECK_FALSE(unknown.stopwords.has_value());
  // It never stems, so names no stemmer, but marks stopwords.
  const auto english = tokenize({"a", "en", TokenizeRequestScheme::Segments});
  CHECK_FALSE(english.stemmer.has_value());
  CHECK(english.stopwords == "en");
  CHECK_FALSE(tokenize({"a", std::nullopt, TokenizeRequestScheme::Segments}).language.has_value());
  CHECK_THROWS_AS(tokenize({"\xFF", "en", TokenizeRequestScheme::Segments}), InvalidArgument);
}

TEST_CASE("A token's kind comes from its characters", "[text]") {
  const auto kind_of = [](const std::string& text) {
    const auto result = tokenize({text, std::nullopt, TokenizeRequestScheme::Segments});
    REQUIRE(result.tokens.size() == 1);
    // Only words and numbers are folded; these are already folded, so each keeps its text.
    CHECK(result.tokens[0].normalized == text);
    return result.tokens[0].kind;
  };
  CHECK(kind_of("e.g") == TokenKind::Word);
  CHECK(kind_of("3rd") == TokenKind::Word);
  CHECK(kind_of("3.5") == TokenKind::Number);
  CHECK(kind_of("!") == TokenKind::Punctuation);
  CHECK(kind_of("+") == TokenKind::Symbol);
  // Emoji presentation: a variation selector, a skin tone, a joined sequence, a keycap, a flag.
  for (const std::string emoji : {"❤️", "👍🏽", "👨‍👩‍👧", "1️⃣", "🇬🇧"})
    CHECK(kind_of(emoji) == TokenKind::Emoji);
  // A pictograph alone is an emoji when it shows as one by default, as 😀 and ⌚ do.
  for (const std::string emoji : {"😀", "⌚", "🏴"})
    CHECK(kind_of(emoji) == TokenKind::Emoji);
  // A tag-sequence flag is one emoji token: a black flag, tag letters and a cancel tag.
  CHECK(
      kind_of("🏴\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F") == TokenKind::Emoji
  );
  CHECK(
      kind_of("🏴\U000E0067\U000E0062\U000E0073\U000E0063\U000E0074\U000E007F") == TokenKind::Emoji
  );
  // Shown as text by default, or asked to be by U+FE0E: a symbol.
  for (const std::string symbol : {"©", "❤", "™", "😀\uFE0E", "⌚\uFE0E"})
    CHECK(kind_of(symbol) == TokenKind::Symbol);
}

TEST_CASE("The index scheme gives kinds but no segmenter or sentences", "[text]") {
  const auto result = tokenize({"cats 42", std::nullopt, TokenizeRequestScheme::Index});
  CHECK_FALSE(result.segmenter.has_value());
  CHECK_FALSE(result.sentences.has_value());
  CHECK(result.version == 3);
  REQUIRE(result.tokens.size() == 2);
  CHECK(result.tokens[0].kind == TokenKind::Word);
  CHECK(result.tokens[1].kind == TokenKind::Number);
}

TEST_CASE("The stems scheme stems case-folded words in the given language", "[text]") {
  const auto english = tokenize({"Running RUNS ran", "en-GB", TokenizeRequestScheme::Stems});
  CHECK(english.scheme == TokenizationScheme::Stems);
  CHECK(english.language == "en-GB");
  CHECK(english.stemmer == "en");
  CHECK(english.stopwords == "en");
  // They name what the scheme chose, whatever the text holds.
  for (const auto* text : {"", "?!"}) {
    const auto empty = tokenize({text, "en", TokenizeRequestScheme::Stems});
    CHECK(empty.stemmer == "en");
    CHECK(empty.stopwords == "en");
  }
  CHECK(normalized(english) == std::vector<std::string>{"run", "run", "ran"});
  CHECK(english.tokens[1].text == "RUNS");
  CHECK(english.tokens[1].start == 8);
  // Only words are stemmed; punctuation and emoji keep their text.
  CHECK(
      normalized(tokenize({"Running, ran! ❤️", "en", TokenizeRequestScheme::Stems})) ==
      std::vector<std::string>{"run", ",", "ran", "!", "❤️"}
  );
  // A keycap between words is an emoji of its own, leaving the words to stem.
  CHECK(
      normalized(tokenize({"Running1️⃣RUNS", "en", TokenizeRequestScheme::Stems})) ==
      std::vector<std::string>{"run", "1️⃣", "run"}
  );
  // Accents stay for the stemmer: French needs them.
  CHECK(
      normalized(tokenize({"Généralement continuellement", "fr", TokenizeRequestScheme::Stems})) ==
      std::vector<std::string>{"général", "continuel"}
  );
}

TEST_CASE("The stems scheme only case-folds without a language Snowball knows", "[text]") {
  // No language, one Snowball lacks, and a Snowball algorithm's name, which isn't a language tag.
  for (const std::optional<std::string> language :
       {std::optional<std::string>{},
        std::optional<std::string>{"xx"},
        std::optional<std::string>{"porter"}}) {
    const auto result = tokenize({"Straße RUNNING", language, TokenizeRequestScheme::Stems});
    CHECK(result.language == language);
    CHECK_FALSE(result.stemmer.has_value());
    CHECK(normalized(result) == std::vector<std::string>{"strasse", "running"});
  }
  CHECK_THROWS_AS(tokenize({"\xFF", "en", TokenizeRequestScheme::Stems}), InvalidArgument);
}

TEST_CASE("Every search table uses the index scheme's tokenizer", "[text]") {
  std::ifstream file(SCHEMA_SQL_PATH);
  REQUIRE(file);
  std::stringstream schema;
  schema << file.rdbuf();
  const auto sql = schema.str();
  const std::regex table(R"(USING fts5\(([^;]*)\);)");
  const std::regex tokenizer(R"(tokenize\s*=\s*'([^']*)')");
  int tables = 0;
  for (auto it = std::sregex_iterator(sql.begin(), sql.end(), table); it != std::sregex_iterator();
       ++it) {
    const auto body = (*it)[1].str();
    std::smatch declared;
    REQUIRE(std::regex_search(body, declared, tokenizer));
    CHECK(declared[1].str() == holder::text::kIndexTokenizer);
    ++tables;
  }
  CHECK(tables >= 4);
}

TEST_CASE("tokenize through the C API", "[text][c-api]") {
  holder_arena* arena = holder_arena_new();
  const holder_tokenization* result = nullptr;
  holder_error* error = nullptr;
  REQUIRE(arena != nullptr);
  holder_tokenize_request request{"Hello wörld", "en", HOLDER_TOKENIZE_REQUEST_SCHEME_INDEX};
  REQUIRE(holder_tokenize(&request, arena, &result, &error) == HOLDER_OK);
  REQUIRE(result != nullptr);
  CHECK(result->scheme == HOLDER_TOKENIZATION_SCHEME_INDEX);
  CHECK(result->language == nullptr);
  REQUIRE(result->tokens.count == 2);
  CHECK(std::string(result->tokens.items[1].text) == "wörld");
  CHECK(std::string(result->tokens.items[1].normalized) == "world");
  CHECK(result->tokens.items[1].start == 6);
  CHECK(result->tokens.items[1].end == 12);

  request = {"text", "", HOLDER_TOKENIZE_REQUEST_SCHEME_INDEX};
  CHECK(holder_tokenize(&request, arena, &result, &error) == HOLDER_ERROR_INVALID_ARGUMENT);
  holder_error_destroy(error);
  error = nullptr;
  request = {"text", nullptr, static_cast<holder_tokenize_request_scheme>(99)};
  CHECK(holder_tokenize(&request, arena, &result, &error) == HOLDER_ERROR_INVALID_ARGUMENT);
  holder_error_destroy(error);
  holder_arena_free(arena);
}
