#include "api/support/UploadTurns.h"
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include <chrono>
#include <future>
#include <memory>
#include <string>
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

TEST_CASE("While stopping, uploads don't wait for a silent store", "[resources]") {
  using holder::api::support::UploadTurns;
  UploadTurns turns;
  std::vector<std::unique_ptr<UploadTurns::Turn>> dead;
  std::vector<std::unique_ptr<UploadTurns::Turn>> slow;
  for (std::size_t i = 0; i < UploadTurns::kAtOnce; ++i) {
    dead.push_back(std::make_unique<UploadTurns::Turn>(turns, "dead"));
    slow.push_back(std::make_unique<UploadTurns::Turn>(turns, "slow"));
  }
  const auto wait_for = [&](const std::string& location) {
    return std::async(std::launch::async, [&turns, location] {
      const UploadTurns::Turn turn(turns, location);
    });
  };
  auto dead_waiting = wait_for("dead");
  auto slow_waiting = wait_for("slow");

  // The daemon isn't stopping yet: the store may be back by the next upload's turn.
  dead.front()->store_not_answering();
  const bool kept_waiting = dead_waiting.wait_for(std::chrono::milliseconds(100)) ==
                            std::future_status::timeout;
  turns.set_stopping(true);
  const bool no_failure_yet = dead_waiting.wait_for(std::chrono::milliseconds(100)) ==
                              std::future_status::timeout;
  dead.front()->store_not_answering();
  const bool gave_up = dead_waiting.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  const bool slow_kept_waiting = slow_waiting.wait_for(std::chrono::milliseconds(100)) ==
                                 std::future_status::timeout;

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  dead.clear();
  slow.clear();
  CHECK(kept_waiting);
  CHECK(no_failure_yet);
  CHECK(gave_up);
  CHECK(slow_kept_waiting);
  CHECK_THROWS(dead_waiting.get());
  CHECK_NOTHROW(slow_waiting.get());
  CHECK(turns.running("dead") == 0);
}
