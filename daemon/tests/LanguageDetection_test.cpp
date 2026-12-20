#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "translation/LanguageDetection.h"

#include <optional>
#include <string>
#include <vector>

using namespace holder::translation;

TEST_CASE("A title is classified by the bytes of its letters", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  // 11 letters in 33 bytes: enough, though a letter count alone would not be.
  CHECK(detect_title_language("日本の歴史・文化・社会・経済（２０２３）") == "ja");
  // 14 Greek letters, 28 bytes.
  CHECK(detect_title_language("Η βιβλιοθήκη μας") == "el");
  CHECK(detect_title_language("The library opens the reading room") == "en");
  // Short Latin text is often misread, so it isn't classified.
  CHECK(detect_title_language("Grüße aus Berlin") == std::nullopt);
  // Digits and punctuation count nothing, however many.
  CHECK(detect_title_language("（２０２３）・・・・・・・・・・・・・・・・") == std::nullopt);
}

TEST_CASE("A page in another script is classified from fewer letters", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  // 62 Cyrillic letters in 124 bytes.
  const holder::contract::ExtractionPage page{
      1,
      "Библиотека открывает читальный зал каждое утро и встречает посетителей."
  };
  LanguageDetectionEvidence evidence;
  CHECK(detect_source_language({&page, 1}, InconclusiveWindows::Skip, evidence) == "ru");
  const holder::contract::ExtractionPage short_page{1, "The library opens every morning."};
  CHECK_THROWS_AS(
      detect_source_language({&short_page, 1}, InconclusiveWindows::Skip, evidence),
      InconclusiveSourceLanguage
  );
}

TEST_CASE("Decomposed text is composed before it is classified", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  // "도서관은 매일 아침 열람실을 엽니다" in NFD: libexttextcat knows only composed Hangul.
  const std::string title = "\u1103\u1169\u1109\u1165\u1100\u116A\u11AB\u110B\u1173\u11AB "
                            "\u1106\u1162\u110B\u1175\u11AF \u110B\u1161\u110E\u1175\u11B7 "
                            "\u110B\u1167\u11AF\u1105\u1161\u11B7\u1109\u1175\u11AF\u110B"
                            "\u1173\u11AF \u110B\u1167\u11B8\u1102\u1175\u1103\u1161";
  CHECK(detect_title_language(title) == "ko");
}

TEST_CASE("libexttextcat's answer names one language, or none", "[translation]") {
  using enum InconclusiveWindows;
  CHECK(language_from_answer("[fr--utf8]", Skip) == "fr");
  CHECK(language_from_answer("[zh-TW-utf8]", Skip) == "zh-Hant");
  CHECK(language_from_answer("UNKNOWN", Skip) == std::nullopt);
  CHECK(language_from_answer("[uk--utf8][ru--utf8]", Skip) == std::nullopt);
  // English with Scots is English only for automatic translation.
  CHECK(language_from_answer("[en--utf8][sco--utf8]", SkipWithEnglishPreference) == "en");
  CHECK(language_from_answer("[en--utf8][sco--utf8]", Skip) == std::nullopt);
  // Hindi with Bhojpuri is Hindi everywhere; Bhojpuri first stays undecided.
  for (const auto inconclusive : {Skip, SkipWithEnglishPreference})
    CHECK(language_from_answer("[hi--utf8][bho--utf8]", inconclusive) == "hi");
  CHECK(language_from_answer("[bho--utf8][hi--utf8]", Skip) == std::nullopt);
}

TEST_CASE(
    "A document skips windows it can't classify, but not ones that disagree",
    "[translation]"
) {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  const holder::contract::ExtractionPage russian{
      1,
      "Библиотека открывает читальный зал каждое утро и встречает посетителей."
  };
  // libexttextcat can't choose between Chinese and Japanese for this page.
  const holder::contract::ExtractionPage chinese{
      2,
      "图书馆每天早上开放阅览室，欢迎来访的读者。读者可以借书，也可以请工作人员帮助查找资料。"
      "图书馆还保存报纸和有关地方历史的其他记录。"
  };
  const holder::contract::ExtractionPage german{
      3,
      "Die Bibliothek öffnet jeden Morgen den Lesesaal und begrüßt die Besucher. Leser können "
      "Bücher ausleihen und um Hilfe bei der Suche nach Informationen bitten."
  };
  LanguageDetectionEvidence evidence;
  const std::vector skipped{russian, chinese};
  CHECK(detect_source_language(skipped, InconclusiveWindows::Skip, evidence) == "ru");
  CHECK(evidence.inconclusive_windows == 1);
  // SkipMinority refuses once fewer than half of the windows are conclusive.
  CHECK(detect_source_language(skipped, InconclusiveWindows::SkipMinority, evidence) == "ru");
  auto chinese_again = chinese;
  chinese_again.page_number = 3;
  const std::vector mostly_unread{russian, chinese, chinese_again};
  CHECK(detect_source_language(mostly_unread, InconclusiveWindows::Skip, evidence) == "ru");
  CHECK_THROWS_AS(
      detect_source_language(mostly_unread, InconclusiveWindows::SkipMinority, evidence),
      InconclusiveSourceLanguage
  );
  const std::vector disagreeing{russian, german};
  CHECK_THROWS_AS(
      detect_source_language(disagreeing, InconclusiveWindows::Skip, evidence),
      ConflictingSourceLanguage
  );
}
