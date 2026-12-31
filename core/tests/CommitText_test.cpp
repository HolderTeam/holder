#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "git/CommitText.h"

using holder::git::readable_text;

TEST_CASE("Commit text that is UTF-8 stays as it is", "[git]") {
  CHECK(readable_text("").empty());
  CHECK(readable_text("Bob Jones") == "Bob Jones");
  CHECK(readable_text("Amélie 😀") == "Amélie 😀");
}

TEST_CASE("Commit text in another encoding becomes valid UTF-8", "[git]") {
  CHECK(readable_text("Am\xE9lie") == "Amélie");
  CHECK(
      readable_text("\x80 5 \x96 \x93"
                    "a\x94") == "€ 5 – “a”"
  );
  CHECK(readable_text("\xFF\x81") == "ÿ\xC2\x81");
  // UTF-8 cut off in the middle, and names that differ in one letter only.
  CHECK(readable_text("Am\xC3") == "AmÃ");
  CHECK(readable_text("Ren\xE9") != readable_text("Ren\xE8"));
}
