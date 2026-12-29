#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "text/Unicode.h"

#include <string>

using holder::text::caseless_key;
using holder::text::equal_ignoring_case;

TEST_CASE("caseless_key folds case across Unicode", "[text][unicode]") {
  CHECK(equal_ignoring_case("Shopping List", "shopping list"));
  CHECK(equal_ignoring_case("Straße", "STRASSE")); // full folding: ß is ss
  CHECK(equal_ignoring_case("\xEF\xAC\x81le", "FILE")); // the ﬁ ligature folds to fi
  CHECK(equal_ignoring_case("ΟΔΟΣ", "οδος")); // final sigma
  CHECK(equal_ignoring_case("οδός", "ΟΔΌΣ"));
  CHECK(equal_ignoring_case("Ärzte", "ärzte"));
  CHECK(caseless_key("ABC") == "abc");
}

TEST_CASE("caseless_key normalises canonically equivalent forms", "[text][unicode]") {
  // é as one character, and as e with a combining acute accent.
  CHECK(equal_ignoring_case("caf\xC3\xA9", "cafe\xCC\x81"));
  CHECK(equal_ignoring_case("CAF\xC3\x89", "cafe\xCC\x81"));
}

TEST_CASE(
    "Name search tolerates Latin accents and apostrophes without changing equality",
    "[identities][text][unicode]"
) {
  const auto key = [](std::string_view name) {
    return holder::text::name_search_key(caseless_key(name));
  };
  CHECK(key("SEÁN O’BRIEN") == key("Sea\u0301n O'Brien"));
  CHECK(key("Seán O’Brien") == "sean o'brien");
  CHECK(key("Nguyễn") == "nguyen");
  CHECK(key("Müller") == "muller");
  CHECK_FALSE(equal_ignoring_case("Seán", "Sean"));
  CHECK_FALSE(equal_ignoring_case("O’Brien", "O'Brien"));
  CHECK(key("Hawaiʻi") != key("Hawai'i"));
  CHECK(key("Søren") != key("Soren"));
  CHECK(key("İpek") == "ipek");
  CHECK(key("王小明") == "王小明");
  CHECK(key("يُوسُف") != key("يوسف"));
  CHECK(key("O'Neil") != key("ONeil"));
  CHECK(key("A  B") != key("A B"));
  CHECK(key("x\xFF") == "x\xFF");
}

TEST_CASE("caseless_key folds after canonical ordering", "[text][unicode]") {
  // Alpha with acute and iota subscript (U+0345), in either order, and precomposed ᾴ (U+1FB4).
  // The subscript folds to a plain iota, so folding before canonical ordering would split them.
  const std::string acute_then_iota = "\xCE\xB1\xCC\x81\xCD\x85";
  const std::string iota_then_acute = "\xCE\xB1\xCD\x85\xCC\x81";
  const std::string precomposed = "\xE1\xBE\xB4";
  CHECK(equal_ignoring_case(acute_then_iota, iota_then_acute));
  CHECK(equal_ignoring_case(precomposed, acute_then_iota));
  CHECK(equal_ignoring_case(precomposed, iota_then_acute));
  // Capital alpha with acute and the subscript, too.
  CHECK(equal_ignoring_case("\xCE\x91\xCD\x85\xCC\x81", precomposed));
}

TEST_CASE("caseless_key keeps compatibility forms and invisible characters", "[text][unicode]") {
  CHECK_FALSE(equal_ignoring_case("x\xC2\xB2", "x2")); // superscript two
  CHECK_FALSE(equal_ignoring_case("\xEF\xBC\xA8", "H")); // full-width H
  CHECK_FALSE(equal_ignoring_case(
      "a\xE2\x80\x8C"
      "b",
      "ab"
  )); // zero-width non-joiner
  CHECK_FALSE(equal_ignoring_case("\xE2\x9D\xA4\xEF\xB8\x8F", "\xE2\x9D\xA4")
  ); // variation selector
}

TEST_CASE("utf8_prefix never splits a character", "[text][unicode]") {
  using holder::text::utf8_prefix;
  CHECK(utf8_prefix("abc", 5) == "abc");
  CHECK(utf8_prefix("abcdef", 3) == "abc");
  // é is two bytes: a cut inside it backs off to before it.
  CHECK(utf8_prefix("a\xC3\xA9", 2) == "a");
  CHECK(utf8_prefix("a\xC3\xA9", 3) == "a\xC3\xA9");
  // An emoji is four bytes.
  CHECK(utf8_prefix("\xF0\x9F\x98\x80x", 3).empty());
}

TEST_CASE("caseless_key leaves text that isn't UTF-8 as it is", "[text][unicode]") {
  const std::string invalid = "A\xFF"
                              "B";
  CHECK(caseless_key(invalid) == invalid);
  CHECK(equal_ignoring_case(invalid, invalid));
  CHECK_FALSE(equal_ignoring_case(
      invalid,
      "a\xFF"
      "b"
  ));
  CHECK(caseless_key("").empty());
}
