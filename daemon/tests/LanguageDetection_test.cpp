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
  // A catalogue page of abbreviations libexttextcat can't place.
  const holder::contract::ExtractionPage catalogue{
      2,
      "ISBN ISSN TIFF JPEG PDF PNG XML HTML CSV ISSN ISBN JPEG TIFF CSV PDF XML PNG HTML HTML XML "
      "ISBN ISSN PNG JPEG CSV TIFF PDF ISBN PDF TIFF PNG ISSN HTML JPEG CSV XML JPEG CSV ISBN PDF "
      "HTML ISSN XML TIFF PNG"
  };
  const holder::contract::ExtractionPage german{
      3,
      "Die Bibliothek öffnet jeden Morgen den Lesesaal und begrüßt die Besucher. Leser können "
      "Bücher ausleihen und um Hilfe bei der Suche nach Informationen bitten."
  };
  LanguageDetectionEvidence evidence;
  const std::vector skipped{russian, catalogue};
  CHECK(detect_source_language(skipped, InconclusiveWindows::Skip, evidence) == "ru");
  CHECK(evidence.inconclusive_windows == 1);
  // SkipMinority refuses once fewer than half of the windows are conclusive.
  CHECK(detect_source_language(skipped, InconclusiveWindows::SkipMinority, evidence) == "ru");
  auto catalogue_again = catalogue;
  catalogue_again.page_number = 3;
  const std::vector mostly_unread{russian, catalogue, catalogue_again};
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

TEST_CASE("Chinese, Japanese and Korean are told apart by script", "[translation]") {
  const std::string simplified = "图书馆每天早上开放阅览室，欢迎来访的读者。读者可以借书，也可以请"
                                 "工作人员帮助查找资料。图书馆还保存报纸和有关地方历史的其他记录。";
  const std::string traditional =
      "圖書館每天早上開放閱覽室，歡迎來訪的讀者。讀者可以借書，也可以請"
      "工作人員幫助查找資料。圖書館還保存報紙和有關地方歷史的其他記錄。";
  CHECK(script_language(simplified) == "zh");
  CHECK(script_language(traditional) == "zh-Hant");
  CHECK(script_language("図書館は毎朝閲覧室を開け、訪れる人を迎えます。") == "ja");
  CHECK(script_language("도서관은 매일 아침 열람실을 엽니다") == "ko");
  // A Japanese name in kana doesn't make Chinese text Japanese.
  CHECK(
      script_language("山田（日语：やまだ たろう）是日本的作家，出生于东京，后来"
                      "在大阪的大学学习文学和历史。他的作品被翻译成多种语言出版。") == "zh"
  );
  // Characters both forms share leave the form undecided.
  CHECK(
      script_language("每天早上大家在公园里散步，有人跑步，有人打球，也有"
                      "人唱歌跳舞。老人坐在山下喝茶，看着年青人在湖上拍照。") == either_chinese
  );
  // Short Han alone may be Japanese, whose 国 and 会 are Simplified Chinese too.
  CHECK(script_language("東京都立中央図書館") == std::nullopt);
  CHECK(script_language("国立国会図書館関西館") == std::nullopt);
  CHECK(script_language(simplified.substr(0, 36)) == std::nullopt);
  // A title asks for Han alone to stay undecided, however long.
  CHECK(script_language(simplified, HanAlone::Undecided) == std::nullopt);
  CHECK(
      script_language("図書館は毎朝閲覧室を開け、訪れる人を迎えます。", HanAlone::Undecided) == "ja"
  );
  // Text mostly in other scripts is left to libexttextcat.
  CHECK(script_language("The Tokyo office (東京) opens at nine.") == std::nullopt);
  CHECK(script_language("２０２３・・・") == std::nullopt);
}

TEST_CASE("Chinese libexttextcat can't place is classified by script", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  // libexttextcat answers Chinese, Traditional Chinese or Japanese for both.
  const holder::contract::ExtractionPage simplified{
      1,
      "图书馆每天早上开放阅览室，欢迎来访的读者。读者可以借书，也可以请工作人员帮助查找资料。"
      "图书馆还保存报纸和有关地方历史的其他记录。"
  };
  const holder::contract::ExtractionPage traditional{
      1,
      "圖書館每天早上開放閱覽室，歡迎來訪的讀者。讀者可以借書，也可以請工作人員幫助查找資料。"
      "圖書館還保存報紙和有關地方歷史的其他記錄。"
  };
  LanguageDetectionEvidence evidence;
  CHECK(detect_source_language({&simplified, 1}, InconclusiveWindows::Skip, evidence) == "zh");
  CHECK(
      detect_source_language({&traditional, 1}, InconclusiveWindows::Skip, evidence) == "zh-Hant"
  );
}

TEST_CASE("A Japanese title in kanji alone isn't taken for Chinese", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  CHECK(detect_title_language("東京都立中央図書館") == std::nullopt);
  CHECK(detect_title_language("国立国会図書館関西館") == std::nullopt);
  CHECK(detect_title_language("東京都立中央図書館特別資料室資料閲覧利用案内") == std::nullopt);
}

TEST_CASE("A Chinese page of shared characters agrees with either form", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  const holder::contract::ExtractionPage traditional{
      1,
      "圖書館每天早上開放閱覽室，歡迎來訪的讀者。讀者可以借書，也可以請"
      "工作人員幫助查找資料。圖書館還保存報紙和有關地方歷史的其他記錄。"
  };
  const holder::contract::ExtractionPage shared{
      2,
      "每天早上大家在公园里散步，有人跑步，有人打球，也有"
      "人唱歌跳舞。老人坐在山下喝茶，看着年青人在湖上拍照。"
  };
  LanguageDetectionEvidence evidence;
  const std::vector pages{traditional, shared};
  CHECK(detect_source_language(pages, InconclusiveWindows::SkipMinority, evidence) == "zh-Hant");
  // Alone, it is most likely Simplified.
  CHECK(detect_source_language({&shared, 1}, InconclusiveWindows::Skip, evidence) == "zh");
}

TEST_CASE("SkipMinority counts pages, not windows", "[translation]") {
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  std::string english;
  for (int i = 0; i < 4; ++i)
    english += "The committee met on Tuesday to discuss the proposed budget for the coming year. "
               "Several members argued that the library should receive more money, because the "
               "number of visitors has grown steadily since the new building opened. Others wanted "
               "to spend the surplus on repairing the roads and improving the parks. After a long "
               "debate, they agreed to publish a report next month and invite residents to comment "
               "on it. ";
  const std::string catalogue =
      "ISBN ISSN TIFF JPEG PDF PNG XML HTML CSV ISSN ISBN JPEG TIFF CSV PDF XML PNG HTML HTML XML "
      "ISBN ISSN PNG JPEG CSV TIFF PDF ISBN PDF TIFF PNG ISSN HTML JPEG CSV XML JPEG CSV ISBN PDF "
      "HTML ISSN XML TIFF PNG";
  // The long English page gives three windows; the catalogue pages one each.
  const std::vector<holder::contract::ExtractionPage> pages{
      {1, english},
      {2, catalogue},
      {3, catalogue}
  };
  LanguageDetectionEvidence evidence;
  CHECK(detect_source_language(pages, InconclusiveWindows::Skip, evidence) == "en");
  CHECK(evidence.inconclusive_windows == 2);
  CHECK_THROWS_AS(
      detect_source_language(pages, InconclusiveWindows::SkipMinority, evidence),
      InconclusiveSourceLanguage
  );
}
