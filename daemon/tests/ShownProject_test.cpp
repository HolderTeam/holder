#include "core/ShownProject.h"

#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

TEST_CASE("The project somebody works in is the last whose cards were asked for", "[sync][shown]") {
  holder::core::ShownProject shown;
  const auto start = holder::core::ShownProject::Clock::now();
  CHECK(shown.within(1h, start).empty());

  shown.request_started("/projects/one/cards", start);
  CHECK(shown.within(10min, start + 1min) == "one");
  shown.request_started("/projects/two/cards/abc/links", start + 1min);
  CHECK(shown.within(10min, start + 2min) == "two");

  // Asked about every project, whichever is open.
  for (const auto* path :
       {"/projects/one/git/sync-status",
        "/projects/one",
        "/projects",
        "/projects//cards",
        "/projects/one/cards-of-others",
        "/home/devices"})
    shown.request_started(path, start + 2min);
  CHECK(shown.within(10min, start + 3min) == "two");
  CHECK(shown.within(10min, start + 12min).empty());
}
