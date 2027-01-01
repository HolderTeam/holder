#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::sync {

// Notices commits in the projects' repositories, whoever makes them, by their logs of HEAD: cheap
// enough to look every second.
class NewCommits {
 public:
  using Clock = std::chrono::steady_clock;

  // What is there when a project is first watched isn't new.
  void watch(const std::vector<std::pair<std::string, std::filesystem::path>>& projects);

  // Those with new commits and none for [quiet], or with one that has waited for [longest]. Each
  // is given once.
  std::vector<std::string> settled(
      Clock::duration quiet,
      Clock::duration longest,
      Clock::time_point now = Clock::now()
  );

 private:
  using Stamp = std::pair<std::filesystem::file_time_type, std::uintmax_t>;
  struct Watched {
    std::filesystem::path log;
    std::optional<Stamp> stamp;
    std::optional<Clock::time_point> first;
    Clock::time_point last;
  };
  static std::optional<Stamp> stamp_of(const std::filesystem::path& log);

  std::map<std::string, Watched> watched_;
};

} // namespace holder::sync
