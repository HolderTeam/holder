#include <catch2/catch_test_macros.hpp>

#include "text/IcuTextSegmenter.h"

#include <unicode/utext.h>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using holder::contract::Span;

std::vector<std::string> pieces(const std::string& text, const std::vector<Span>& spans) {
  std::vector<std::string> out;
  for (const auto& span : spans)
    out.push_back(text.substr(
        static_cast<std::size_t>(span.start),
        static_cast<std::size_t>(span.end - span.start)
    ));
  return out;
}

} // namespace

TEST_CASE("ICU divides text into tokens and sentences by UTF-8 byte offsets", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  const std::string text = "  Café au lait? It's 3.50 \xF0\x9F\x98\x80 today.\n";
  const auto result = segmenter->segment(text, std::nullopt);
  CHECK(result.segmenter.rfind("icu ", 0) == 0);
  CHECK(
      pieces(text, result.tokens) ==
      std::vector<
          std::string>{"Café", "au", "lait", "?", "It's", "3.50", "\xF0\x9F\x98\x80", "today", "."}
  );
  CHECK(
      pieces(text, result.sentences) ==
      std::vector<std::string>{"Café au lait?", "It's 3.50 \xF0\x9F\x98\x80 today."}
  );
}

TEST_CASE("ICU keeps each emoji sequence and punctuation mark whole", "[text]") {
  // As core's own segmenter does: ❤️, a skin tone, flags, a joined family, a keycap, then "!?".
  const std::string england = "🏴\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F";
  const std::string text = "I ❤️ those 👍🏽 🇬🇧 " + england + " 👨‍👩‍👧 😀 1️⃣!?";
  CHECK(
      pieces(text, holder::text::make_icu_text_segmenter()->segment(text, std::nullopt).tokens) ==
      std::vector<std::string>{
          "I",
          "❤️",
          "those",
          "👍🏽",
          "🇬🇧",
          england,
          "👨‍👩‍👧",
          "😀",
          "1️⃣",
          "!",
          "?"
      }
  );
}

TEST_CASE("ICU divides emoji, symbols and other numbers from words, as core does", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  const auto divide = [&](const std::string& text) {
    return pieces(text, segmenter->segment(text, std::nullopt).tokens);
  };
  CHECK(divide("shoes❤️ love😀you") == std::vector<std::string>{"shoes", "❤️", "love", "😀", "you"});
  CHECK(divide("#hashtag @name") == std::vector<std::string>{"#", "hashtag", "@", "name"});
  CHECK(divide("C++ C# word™") == std::vector<std::string>{"C", "+", "+", "C", "#", "word", "™"});
  CHECK(divide("x² 10² H₂O") == std::vector<std::string>{"x", "²", "10", "²", "H", "₂", "O"});
  CHECK(divide("½cup ①②") == std::vector<std::string>{"½", "cup", "①", "②"});
  CHECK(divide("a٣b ३४ Ⅻth") == std::vector<std::string>{"a٣b", "३४", "Ⅻth"});
}

TEST_CASE("Through core, each keycap ICU joins to its neighbours is a token of its own", "[text]") {
  // ICU looks past a keycap's marks; core divides them as it does its own segmenter's tokens.
  const std::string text = "1️⃣2️⃣ Running1️⃣RUNS 12.3️⃣ 1️⃣\u00AD.2 \u0600 x";
  CHECK(
      pieces(text, holder::text::make_icu_text_segmenter()->segment(text, std::nullopt).tokens) ==
      std::vector<std::string>{"1️⃣2️⃣", "Running1️⃣RUNS", "12.3️⃣", "1️⃣\u00AD.2", "\u0600", "x"}
  );
  holder::contract::register_text_segmenter(holder::text::make_icu_text_segmenter());
  const auto result = holder::contract::segment({text, std::nullopt});
  holder::contract::register_text_segmenter(nullptr);
  CHECK(
      pieces(text, result.tokens) ==
      std::vector<std::string>{
          "1️⃣",
          "2️⃣",
          "Running",
          "1️⃣",
          "RUNS",
          "12",
          ".",
          "3️⃣",
          "1️⃣",
          "\u00AD",
          ".",
          "2",
          "\u0600",
          "x"
      }
  );
}

TEST_CASE("ICU divides languages written without spaces into words", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  // ICU's dictionaries decide where the words fall; their exact choice may change by version.
  for (const std::string text : {"今日は晴れです。", "สวัสดีครับ", "我们去北京"}) {
    CAPTURE(text);
    const auto result = segmenter->segment(text, std::nullopt);
    CHECK(result.tokens.size() > 1);
    std::int32_t previous = 0;
    for (const auto& word : result.tokens) {
      CHECK(word.start >= previous);
      CHECK(word.end > word.start);
      previous = word.end;
    }
    CHECK(previous <= static_cast<std::int32_t>(text.size()));
  }
}

TEST_CASE("ICU uses the caller's language, and the root locale for one it cannot read", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  const std::string text = "Hello there. Bye.";
  for (const std::optional<std::string> language :
       {std::optional<std::string>{"en-GB"}, std::optional<std::string>{"not a tag!"}}) {
    CHECK(
        pieces(text, segmenter->segment(text, language).sentences) ==
        std::vector<std::string>{"Hello there.", "Bye."}
    );
  }
  CHECK(segmenter->segment("", std::nullopt).tokens.empty());
  CHECK(segmenter->segment("   ", std::nullopt).sentences.empty());
}

TEST_CASE("ICU failing to create a break iterator is an error, not a crash", "[text]") {
  UErrorCode status = U_ZERO_ERROR;
  icu::LocalUTextPointer text(utext_openUTF8(nullptr, "a", 1, &status));
  REQUIRE(U_SUCCESS(status));
  using holder::text::detail::break_iterator;
  const auto out_of_memory = [](const icu::Locale&, UErrorCode& error) -> icu::BreakIterator* {
    error = U_MEMORY_ALLOCATION_ERROR;
    return nullptr;
  };
  const auto nothing = [](const icu::Locale&, UErrorCode&) -> icu::BreakIterator* {
    return nullptr;
  };
  CHECK_THROWS_AS(
      break_iterator(out_of_memory, icu::Locale::getRoot(), text.getAlias()),
      std::runtime_error
  );
  CHECK_THROWS_AS(
      break_iterator(nothing, icu::Locale::getRoot(), text.getAlias()),
      std::runtime_error
  );
  CHECK(
      break_iterator(
          icu::BreakIterator::createWordInstance,
          icu::Locale::getRoot(),
          text.getAlias()
      ) != nullptr
  );
}
