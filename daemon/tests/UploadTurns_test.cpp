#include "api/support/UploadTurns.h"
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include <chrono>
#include <future>
#include <memory>
#include <vector>

TEST_CASE("A few uploads at a time go to each storage location", "[resources]") {
  using holder::api::support::UploadTurns;
  UploadTurns turns;
  std::vector<std::unique_ptr<UploadTurns::Turn>> busy;
  for (std::size_t i = 0; i < UploadTurns::kAtOnce; ++i)
    busy.push_back(std::make_unique<UploadTurns::Turn>(turns, "stuck"));

  auto waiting = std::async(std::launch::async, [&] {
    const UploadTurns::Turn turn(turns, "stuck");
  });
  // Another location's upload doesn't wait for them.
  auto other = std::async(std::launch::async, [&] {
    const UploadTurns::Turn turn(turns, "other");
  });
  const bool other_went = other.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  const bool waited = waiting.wait_for(std::chrono::milliseconds(100)) ==
                      std::future_status::timeout;
  const auto running = turns.running("stuck");

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  busy.pop_back();
  const bool went = waiting.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  busy.clear();
  CHECK(other_went);
  CHECK(waited);
  CHECK(running == UploadTurns::kAtOnce);
  CHECK(went);
  waiting.get();
  CHECK(turns.running("stuck") == 0);
}
