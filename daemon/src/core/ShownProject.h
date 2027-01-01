#pragma once

#include <chrono>
#include <mutex>
#include <string>
#include <string_view>

namespace holder::core {

// The project somebody is working in: the last one whose cards a client asked for, or that it
// changed. Only a guess, for syncing it sooner than the others.
class ShownProject {
 public:
  using Clock = std::chrono::steady_clock;

  // [path] is a request's. Only /projects/{id}/cards and what is below it count: clients ask how
  // other projects sync, too.
  void request_started(std::string_view path, Clock::time_point now = Clock::now()) {
    constexpr std::string_view kProjects = "/projects/";
    constexpr std::string_view kCards = "/cards";
    if (!path.starts_with(kProjects)) return;
    path.remove_prefix(kProjects.size());
    const auto end = path.find('/');
    if (end == 0 || end == std::string_view::npos) return;
    const auto rest = path.substr(end);
    if (!rest.starts_with(kCards) || (rest.size() > kCards.size() && rest[kCards.size()] != '/'))
      return;
    const std::lock_guard lock(mutex_);
    project_id_ = path.substr(0, end);
    asked_at_ = now;
  }

  // Empty when nobody has asked for that long.
  std::string within(Clock::duration time, Clock::time_point now = Clock::now()) const {
    const std::lock_guard lock(mutex_);
    return now - asked_at_ <= time ? project_id_ : std::string();
  }

 private:
  mutable std::mutex mutex_;
  std::string project_id_;
  Clock::time_point asked_at_;
};

inline ShownProject& shown_project() {
  static ShownProject shown;
  return shown;
}

} // namespace holder::core
