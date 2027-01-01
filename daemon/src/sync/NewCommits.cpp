#include "sync/NewCommits.h"

#include <system_error>

namespace holder::sync {

std::optional<NewCommits::Stamp> NewCommits::stamp_of(const std::filesystem::path& log) {
  std::error_code error;
  const auto written = std::filesystem::last_write_time(log, error);
  if (error) return std::nullopt;
  const auto size = std::filesystem::file_size(log, error);
  if (error) return std::nullopt;
  return Stamp{written, size};
}

void NewCommits::watch(const std::vector<std::pair<std::string, std::filesystem::path>>& projects) {
  std::map<std::string, Watched> now;
  for (const auto& [id, root] : projects) {
    const auto log = root / ".git" / "logs" / "HEAD";
    const auto known = watched_.find(id);
    now[id] = known != watched_.end() && known->second.log == log
                  ? known->second
                  : Watched{log, stamp_of(log), std::nullopt, {}};
  }
  watched_ = std::move(now);
}

std::vector<std::string> NewCommits::settled(
    Clock::duration quiet,
    Clock::duration longest,
    Clock::time_point now
) {
  std::vector<std::string> out;
  for (auto& [id, project] : watched_) {
    if (auto stamp = stamp_of(project.log); stamp != project.stamp) {
      project.stamp = std::move(stamp);
      project.last = now;
      if (!project.first) project.first = now;
    }
    if (!project.first) continue;
    if (now - project.last < quiet && now - *project.first < longest) continue;
    project.first.reset();
    out.push_back(id);
  }
  return out;
}

} // namespace holder::sync
