#include <catch2/catch_test_macros.hpp>

#include "text/IcuTextSegmenter.h"

#include <cstdint>
#include <optional>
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

TEST_CASE("ICU divides text into words and sentences by UTF-8 byte offsets", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  const std::string text = "  Café au lait? It's 3.50 \xF0\x9F\x98\x80 today.\n";
  const auto result = segmenter->segment(text, std::nullopt);
  CHECK(result.segmenter.rfind("icu ", 0) == 0);
  CHECK(
      pieces(text, result.words) ==
      std::vector<std::string>{"Café", "au", "lait", "It's", "3.50", "today"}
  );
  CHECK(
      pieces(text, result.sentences) ==
      std::vector<std::string>{"Café au lait?", "It's 3.50 \xF0\x9F\x98\x80 today."}
  );
}

TEST_CASE("ICU divides languages written without spaces into words", "[text]") {
  const auto segmenter = holder::text::make_icu_text_segmenter();
  // ICU's dictionaries decide where the words fall; their exact choice may change by version.
  for (const std::string text : {"今日は晴れです。", "สวัสดีครับ", "我们去北京"}) {
    CAPTURE(text);
    const auto result = segmenter->segment(text, std::nullopt);
    CHECK(result.words.size() > 1);
    std::int32_t previous = 0;
    for (const auto& word : result.words) {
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
  CHECK(segmenter->segment("", std::nullopt).words.empty());
  CHECK(segmenter->segment("   ", std::nullopt).sentences.empty());
}
