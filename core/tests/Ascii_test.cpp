#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "card/TagExtractor.h"
#include "project/ProjectPaths.h"
#include "text/Ascii.h"

#include <cctype>
#include <clocale>
#include <string>

namespace {

// As Python does for the programs it runs. Only a Mac then counts bytes of other characters as
// letters.
class Utf8Locale {
 public:
  Utf8Locale() {
    for (const char* name : {"C.UTF-8", "en_US.UTF-8", ".UTF-8"}) {
      if (std::setlocale(LC_CTYPE, name) != nullptr) return;
    }
  }
  ~Utf8Locale() { std::setlocale(LC_CTYPE, before_.c_str()); }
  Utf8Locale(const Utf8Locale&) = delete;
  Utf8Locale& operator=(const Utf8Locale&) = delete;

 private:
  std::string before_ = std::setlocale(LC_CTYPE, nullptr);
};

} // namespace

TEST_CASE("The plain letter checks are those of the C locale", "[ascii]") {
  namespace ascii = holder::text::ascii;
  const std::string before = std::setlocale(LC_CTYPE, nullptr);
  REQUIRE(std::setlocale(LC_CTYPE, "C") != nullptr);
  for (int c = 0; c < 256; ++c) {
    CAPTURE(c);
    CHECK(ascii::is_digit(c) == (std::isdigit(c) != 0));
    CHECK(ascii::is_upper(c) == (std::isupper(c) != 0));
    CHECK(ascii::is_letter(c) == (std::isalpha(c) != 0));
    CHECK(ascii::is_letter_or_digit(c) == (std::isalnum(c) != 0));
    CHECK(ascii::is_hex_digit(c) == (std::isxdigit(c) != 0));
    CHECK(ascii::is_space(c) == (std::isspace(c) != 0));
    CHECK(ascii::to_lower(c) == std::tolower(c));
    CHECK(ascii::to_upper(c) == std::toupper(c));
  }
  std::setlocale(LC_CTYPE, before.c_str());
}

TEST_CASE("Tags and names are the same whatever the locale", "[ascii][tag_extractor]") {
  const Utf8Locale locale;
  CHECK_FALSE(holder::core::is_valid_tag("\u00b5"));
  CHECK_FALSE(holder::core::is_valid_tag("caf\u00e9"));
  CHECK(holder::core::normalize_tag("Caf\u00c9") == "caf\u00c9");
  CHECK(holder::core::name_from_folder("\u00c9t\u00c9-notes") == "\u00c9t\u00c9 Notes");
}
