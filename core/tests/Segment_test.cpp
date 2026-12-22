#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "text/Segment.h"
#include <holder/holder_api.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace holder::contract;

std::vector<std::string> pieces(const std::string& text, const std::vector<Span>& spans) {
  std::vector<std::string> out;
  for (const auto& span : spans)
    out.push_back(text.substr(span.start, span.end - span.start));
  return out;
}

std::vector<std::string> tokens(const std::string& text) {
  return pieces(text, segment({text, std::nullopt}).tokens);
}

std::vector<std::string> sentences(const std::string& text) {
  return pieces(text, segment({text, std::nullopt}).sentences);
}

class FixedSegmenter final : public TextSegmenter {
 public:
  explicit FixedSegmenter(Segmentation result)
      : result_(std::move(result)) {}
  Segmentation segment(const std::string&, const std::optional<std::string>& language) override {
    seen_language = language;
    return result_;
  }
  std::optional<std::string> seen_language;

 private:
  Segmentation result_;
};

// Puts core's own segmenter back however a test ends.
struct Unregister {
  ~Unregister() { register_text_segmenter(nullptr); }
};

} // namespace

TEST_CASE("core's segmenter finds tokens as Unicode text segmentation does", "[text]") {
  CHECK(segment({"", std::nullopt}).segmenter == "utf8proc");
  CHECK(
      tokens("Hello, world! It's 3.14 and 1,000 cats_dogs.") ==
      std::vector<
          std::string>{"Hello", ",", "world", "!", "It's", "3.14", "and", "1,000", "cats_dogs", "."}
  );
  // Apostrophes and stops join only letters to letters or digits to digits.
  CHECK(
      tokens("'quoted' U.S.A. 3.x x.3 rock 'n' roll") ==
      std::vector<std::string>{
          "'",
          "quoted",
          "'",
          "U.S.A",
          ".",
          "3",
          ".",
          "x",
          "x",
          ".",
          "3",
          "rock",
          "'",
          "n",
          "'",
          "roll"
      }
  );
  // A combining accent stays with its letter; a symbol or emoji is a token of its own.
  CHECK(
      tokens("cafe\xCC\x81 + \xF0\x9F\x98\x80 \xC3\xA9t\xC3\xA9") ==
      std::vector<std::string>{"cafe\xCC\x81", "+", "\xF0\x9F\x98\x80", "\xC3\xA9t\xC3\xA9"}
  );
  // A combining accent doesn't hide the letter before it from a join.
  CHECK(
      tokens("cafe\xCC\x81's caf\xC3\xA9's") ==
      std::vector<std::string>{"cafe\xCC\x81's", "caf\xC3\xA9's"}
  );
  // Without a dictionary, a run of Japanese is one word.
  CHECK(tokens("今日は晴れ。") == std::vector<std::string>{"今日は晴れ", "。"});
}

TEST_CASE("core's segmenter keeps each emoji sequence and punctuation mark whole", "[text]") {
  // ❤️ with its variation selector, 👍🏽 with its skin tone, a flag, a joined family, a keycap,
  // then two punctuation marks.
  CHECK(
      tokens("I ❤️ those 👍🏽 🇬🇧 👨‍👩‍👧 1️⃣!?") ==
      std::vector<std::string>{"I", "❤️", "those", "👍🏽", "🇬🇧", "👨‍👩‍👧", "1️⃣", "!", "?"}
  );
}

TEST_CASE("core's segmenter divides emoji, symbols and other numbers from words", "[text]") {
  // As ICU does: emoji, # and @ beside a word are tokens of their own, and so are numbers words
  // don't hold, such as superscripts, fractions and circled digits.
  CHECK(tokens("shoes❤️ love😀you") == std::vector<std::string>{"shoes", "❤️", "love", "😀", "you"});
  CHECK(tokens("#hashtag @name") == std::vector<std::string>{"#", "hashtag", "@", "name"});
  CHECK(tokens("C++ C# word™") == std::vector<std::string>{"C", "+", "+", "C", "#", "word", "™"});
  CHECK(tokens("x² 10² H₂O") == std::vector<std::string>{"x", "²", "10", "²", "H", "₂", "O"});
  CHECK(tokens("½cup ①②") == std::vector<std::string>{"½", "cup", "①", "②"});
  // Decimal digits in any script, and letter numbers such as Roman numerals, join words.
  CHECK(tokens("a٣b ३४ Ⅻth") == std::vector<std::string>{"a٣b", "३४", "Ⅻth"});
}

TEST_CASE("each keycap is a token of its own", "[text]") {
  // Word segmentation looks past a keycap's marks, joining it to the digits and letters around it.
  CHECK(
      tokens("1️⃣2️⃣ Running1️⃣RUNS #️⃣x 3⃣") ==
      std::vector<std::string>{"1️⃣", "2️⃣", "Running", "1️⃣", "RUNS", "#️⃣", "x", "3⃣"}
  );
  // A mark that joined the keycap's digit to its neighbour stands alone without it.
  CHECK(
      tokens("12.3️⃣ 3️⃣.5 1,000.2️⃣3") ==
      std::vector<std::string>{"12", ".", "3️⃣", "3️⃣", ".", "5", "1,000", ".", "2️⃣", "3"}
  );
  CHECK(tokens("1️⃣\u00AD.2") == std::vector<std::string>{"1️⃣", "\u00AD", ".", "2"});
  // As a host's segmenter divides them, too.
  Unregister unregister;
  const std::string text = "1️⃣2️⃣ Running1️⃣RUNS";
  register_text_segmenter(std::make_shared<FixedSegmenter>(
      Segmentation{"test", {{0, 14}, {15, static_cast<std::int32_t>(text.size())}}, {}}
  ));
  CHECK(
      pieces(text, segment({text, std::nullopt}).tokens) ==
      std::vector<std::string>{"1️⃣", "2️⃣", "Running", "1️⃣", "RUNS"}
  );
  // Core doesn't join tokens: a keycap a host divides stays divided.
  register_text_segmenter(
      std::make_shared<FixedSegmenter>(Segmentation{"test", {{0, 1}, {1, 4}, {4, 7}}, {}})
  );
  CHECK(segment({"1️⃣", std::nullopt}).tokens.size() == 3);
}

TEST_CASE("core's segmenter keeps a number sign with its number, and spaces outside", "[text]") {
  // U+0600 ARABIC NUMBER SIGN joins what follows it into one character, even a space.
  const auto spans = segment({"\u0600 x", std::nullopt}).tokens;
  REQUIRE(spans.size() == 2);
  CHECK(spans[0].start == 0);
  CHECK(spans[0].end == 2);
  CHECK(spans[1].start == 3);
  CHECK(
      tokens("\u0600\u0661\u0662 \u0600ab a\u0600b \u0600,1 \u0600!") ==
      std::vector<
          std::string>{"\u0600\u0661\u0662", "\u0600ab", "a\u0600b", "\u0600,1", "\u0600", "!"}
  );
  // A word looks past a soft hyphen, but not a zero-width space; one alone is a token, as in ICU.
  CHECK(
      tokens("co\u00ADoperate a\u200Bb \u00ADab") ==
      std::vector<std::string>{"co\u00ADoperate", "a", "\u200B", "b", "\u00AD", "ab"}
  );
}

TEST_CASE("core's segmenter finds sentences as Unicode text segmentation does", "[text]") {
  CHECK(
      sentences("  Hello, world!  It's 3.14 today.  ") ==
      std::vector<std::string>{"Hello, world!", "It's 3.14 today."}
  );
  // A full stop before a lower-case word is an abbreviation.
  CHECK(
      sentences("See e.g. this one. Next one") ==
      std::vector<std::string>{"See e.g. this one.", "Next one"}
  );
  CHECK(
      sentences("\"Really?!\" She left.") == std::vector<std::string>{"\"Really?!\"", "She left."}
  );
  // Chinese and Japanese stops need no space after them; a line break ends a sentence.
  CHECK(
      sentences("今日は晴れ。明日は雨。") == std::vector<std::string>{"今日は晴れ。", "明日は雨。"}
  );
  // Full stops alone may be an abbreviation; another stop after them still ends the sentence.
  CHECK(sentences("Wait...! then go.") == std::vector<std::string>{"Wait...!", "then go."});
  CHECK(sentences("Wait... then go.") == std::vector<std::string>{"Wait... then go."});
  CHECK(sentences("はい!？次です。") == std::vector<std::string>{"はい!？", "次です。"});
  CHECK(sentences("Title\r\nBody text\n\n") == std::vector<std::string>{"Title", "Body text"});
  CHECK(sentences(" \n ").empty());
}

TEST_CASE("segment refuses text that is not valid UTF-8", "[text]") {
  CHECK_THROWS_AS(segment({"\xFF", std::nullopt}), InvalidArgument);
  CHECK_THROWS_AS(segment({"\xE6\x97", std::nullopt}), InvalidArgument);
  CHECK_THROWS_AS(segment({std::string("a\0b", 3), std::nullopt}), InvalidArgument);
}

TEST_CASE("a registered segmenter divides the text, with its spans checked", "[text]") {
  Unregister unregister;
  auto host = std::make_shared<FixedSegmenter>(Segmentation{"test", {{0, 2}, {3, 5}}, {{0, 5}}});
  register_text_segmenter(host);
  const auto result = segment({"ab cd", "fr"});
  CHECK(result.segmenter == "test");
  CHECK(pieces("ab cd", result.tokens) == std::vector<std::string>{"ab", "cd"});
  CHECK(host->seen_language == "fr");

  // Spans past the end, empty, overlapping, out of order or inside a character are the host's
  // failure.
  for (const auto& bad : std::vector<
           std::vector<Span>>{{{0, 6}}, {{2, 2}}, {{0, 3}, {2, 4}}, {{3, 5}, {0, 2}}, {{-1, 2}}}) {
    register_text_segmenter(std::make_shared<FixedSegmenter>(Segmentation{"bad", bad, {}}));
    CHECK_THROWS_AS(segment({"ab cd", std::nullopt}), std::runtime_error);
  }
  // The contract requires a name; a C++ host doesn't pass through the C adapter's check.
  for (const auto& name : {std::string(), std::string("\xFF"), std::string("ab\0c", 4)}) {
    register_text_segmenter(std::make_shared<FixedSegmenter>(Segmentation{name, {}, {}}));
    CHECK_THROWS_AS(segment({"ab cd", std::nullopt}), std::runtime_error);
  }
  register_text_segmenter(std::make_shared<FixedSegmenter>(Segmentation{"bad", {}, {{0, 1}}}));
  CHECK_THROWS_AS(segment({"\xC3\xA9", std::nullopt}), std::runtime_error);

  register_text_segmenter(nullptr);
  CHECK(segment({"ab cd", std::nullopt}).segmenter == "utf8proc");
}

namespace {

int c_segment(
    void* user_data,
    const char* text,
    const char* language,
    holder_arena* arena,
    holder_segmentation* out,
    char** out_error
) {
  (void)out_error;
  *static_cast<std::string*>(user_data) = language ? language : "null";
  const char name[] = "c host";
  auto* segmenter = static_cast<char*>(holder_arena_alloc(arena, sizeof name));
  std::memcpy(segmenter, name, sizeof name);
  auto* spans = static_cast<holder_span*>(holder_arena_alloc(arena, sizeof(holder_span)));
  spans[0] = {0, static_cast<int32_t>(std::strlen(text))};
  out->segmenter = segmenter;
  out->tokens = {spans, 1};
  out->sentences = {spans, 1};
  return 0;
}

void c_destroy(void* user_data) { *static_cast<std::string*>(user_data) = "destroyed"; }

} // namespace

TEST_CASE("a C host's segmenter answers holder_segment", "[text][capi]") {
  Unregister unregister;
  std::string seen;
  const holder_text_segmenter_callbacks callbacks{c_segment};
  holder_error* error = nullptr;
  REQUIRE(holder_register_text_segmenter(&callbacks, &seen, c_destroy, &error) == HOLDER_OK);

  holder_arena* arena = holder_arena_new();
  const holder_segment_request request{"Hello there", "en"};
  const holder_segmentation* result = nullptr;
  REQUIRE(holder_segment(&request, arena, &result, &error) == HOLDER_OK);
  CHECK(std::string(result->segmenter) == "c host");
  REQUIRE(result->tokens.count == 1);
  CHECK(result->tokens.items[0].end == 11);
  CHECK(seen == "en");
  holder_arena_free(arena);

  register_text_segmenter(nullptr);
  CHECK(seen == "destroyed");
}

TEST_CASE("letter_count counts Unicode letters only", "[text]") {
  using holder::text::letter_count;
  CHECK(letter_count("") == 0);
  CHECK(letter_count("Ab c1!") == 3);
  // Composed and decomposed é count the same; a mark on its own is no letter.
  CHECK(letter_count("caf\xC3\xA9") == 4);
  CHECK(letter_count("cafe\xCC\x81") == 4);
  CHECK(letter_count("\xCC\x81") == 0);
  CHECK(letter_count("日本の歴史・文化・社会・経済（２０２３）") == 11);
  // Devanagari vowel signs and the virama are marks: ह न द are the letters.
  CHECK(letter_count("हिन्दी") == 3);
  CHECK(letter_count("ไทย") == 3);
  // No normalisation: decomposed Hangul syllables are three jamo letters each.
  CHECK(letter_count("한글") == 2);
  CHECK(
      letter_count("\xE1\x84\x92\xE1\x85\xA1\xE1\x86\xAB\xE1\x84\x80\xE1\x85\xB3\xE1\x86\xAF") == 6
  );
  // Symbols, emoji, punctuation and digits in any script.
  CHECK(letter_count("★★★ \xF0\x9F\x93\x84 —— ①② ٢٠٢٣") == 0);
  CHECK(
      letter_count("a\xFF\xC3"
                   "b") == 2
  );
}
