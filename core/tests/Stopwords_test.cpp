#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "text/Stem.h"
#include "text/Stopwords.h"
#include "text/Unicode.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace holder::contract;

// Each token's text, and whether it is a stopword.
std::vector<std::pair<std::string, bool>> marked(
    const std::string& text,
    std::optional<std::string> language,
    TokenizeRequestScheme scheme = TokenizeRequestScheme::Segments
) {
  std::vector<std::pair<std::string, bool>> out;
  for (const auto& token : tokenize({text, std::move(language), scheme}).tokens)
    out.emplace_back(token.text, token.stopword);
  return out;
}

} // namespace

TEST_CASE("Every stopword list is folded as the tokeniser folds, and sorted", "[text]") {
  const auto lists = holder::text::stopword_lists();
  REQUIRE(lists.size() >= 18);
  CHECK(std::ranges::is_sorted(lists, {}, &holder::text::StopwordList::language));
  CHECK(
      std::ranges::adjacent_find(lists, {}, &holder::text::StopwordList::language) == lists.end()
  );
  for (const auto& list : lists) {
    INFO(list.language);
    CHECK(list.language == holder::text::primary_subtag(list.language));
    CHECK(list.list.size() == 2);
    REQUIRE(holder::text::stopword_list(list.list) != nullptr);
    CHECK(holder::text::stopword_list(list.list)->words.data() == list.words.data());
    CHECK_FALSE(list.words.empty());
    CHECK(std::ranges::is_sorted(list.words));
    CHECK(std::ranges::adjacent_find(list.words) == list.words.end());
    for (const auto word : list.words) {
      INFO(word);
      CHECK(holder::text::caseless_key(word) == word);
    }
  }
}

TEST_CASE("segments and stems mark stopwords in the text's language", "[text]") {
  const std::vector<std::pair<std::string, bool>> expected{
      {"The", true},
      {"cats", false},
      {"were", true},
      {"under", true},
      {"the", true},
      {"table", false},
      {".", false}
  };
  CHECK(marked("The cats were under the table.", "en") == expected);
  // Stopwords are matched before stemming: "under" stems to "under", "were" to "were".
  CHECK(marked("The cats were under the table.", "en", TokenizeRequestScheme::Stems) == expected);
  CHECK(
      marked("Daß ich für dich", "de") ==
      std::vector<std::pair<std::string, bool>>{
          {"Daß", true},
          {"ich", true},
          {"für", true},
          {"dich", true}
      }
  );
  CHECK(
      marked("Le chat", "fr") ==
      std::vector<std::pair<std::string, bool>>{{"Le", true}, {"chat", false}}
  );
}

TEST_CASE("A stopword list is chosen by the language tag's primary subtag", "[text]") {
  for (const auto* language : {"en", "en-GB", "EN_us", "eng"})
    CHECK(marked("the", language).front().second);
  for (const auto* language : {"no", "nb", "nn", "nob"})
    CHECK(marked("ikke", language).front().second);
}

TEST_CASE("A result names the stopword list and the stemmer it used apart", "[text]") {
  // Snowball has Norwegian stopwords for nb but no stemmer for it.
  const auto bokmal = tokenize({"ikke", "nb", TokenizeRequestScheme::Stems});
  CHECK(bokmal.language == "nb");
  CHECK_FALSE(bokmal.stemmer.has_value());
  CHECK(bokmal.stopwords == "no");
  CHECK(bokmal.tokens.front().stopword);
  const auto index = tokenize({"the", "en", TokenizeRequestScheme::Index});
  CHECK_FALSE(index.stemmer.has_value());
  CHECK_FALSE(index.stopwords.has_value());
}

TEST_CASE("Nothing is a stopword without a language, or a list, or in index", "[text]") {
  CHECK_FALSE(marked("the", std::nullopt).front().second);
  CHECK_FALSE(marked("the", "zh").front().second);
  CHECK_FALSE(marked("the", "english").front().second);
  CHECK_FALSE(marked("the", "en", TokenizeRequestScheme::Index).front().second);
  // Only words: a number or a mark is never a stopword.
  CHECK(
      marked("a 1 !", "en") ==
      std::vector<std::pair<std::string, bool>>{{"a", true}, {"1", false}, {"!", false}}
  );
}

TEST_CASE("A stopword with an apostrophe matches either apostrophe", "[text]") {
  for (const auto* text : {"don't", "Don’t"}) {
    INFO(text);
    const auto tokens = marked(text, "en");
    REQUIRE(tokens.size() == 1);
    CHECK(tokens.front().second);
  }
}
