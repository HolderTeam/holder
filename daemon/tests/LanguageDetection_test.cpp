#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "translation/LanguageDetection.h"

#include <optional>
#include <string>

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
  CHECK(detect_source_language({&page, 1}, InconclusiveWindows::Reject, evidence) == "ru");
  const holder::contract::ExtractionPage short_page{1, "The library opens every morning."};
  CHECK_THROWS_AS(
      detect_source_language({&short_page, 1}, InconclusiveWindows::Reject, evidence),
      InconclusiveSourceLanguage
  );
}
