#include "sync/NewCommits.h"

#include "http_test_helpers.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

using namespace std::chrono_literals;

TEST_CASE("New commits are given once, when they have stopped coming", "[sync][new-commits]") {
  const auto root = holder::test::make_temp_dir();
  std::filesystem::create_directories(root / ".git" / "logs");
  const auto commit = [&] {
    std::ofstream(root / ".git" / "logs" / "HEAD", std::ios::app) << "a commit\n";
  };
  const std::vector<std::string> ours{"ours"};
  commit();
  holder::sync::NewCommits commits;
  commits.watch({{"ours", root}, {"no repository yet", root / "missing"}});
  const auto start = holder::sync::NewCommits::Clock::now();
  const auto settled_at = [&](std::chrono::seconds after) {
    // Watching again, as the worker does now and then, forgets nothing.
    commits.watch({{"ours", root}, {"no repository yet", root / "missing"}});
    return commits.settled(5s, 30s, start + after);
  };
  // It was there before.
  CHECK(settled_at(0s).empty());
  CHECK(settled_at(10s).empty());

  commit();
  CHECK(settled_at(11s).empty());
  commit();
  CHECK(settled_at(14s).empty());
  CHECK(settled_at(18s).empty());
  CHECK(settled_at(19s) == ours);
  CHECK(settled_at(60s).empty());

  // Somebody who keeps writing.
  for (auto at = 100s; at < 130s; at += 3s) {
    commit();
    CHECK(settled_at(at).empty());
  }
  commit();
  CHECK(settled_at(130s) == ours);
}
