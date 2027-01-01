#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace holder::platform {
class Db;
}

namespace holder::api {

struct TagJob;

// Owned by one Listener. Preview and permission disappear with the daemon.
// The history ledger only describes outcomes and can never authorize work.
class TagAssignments {
 public:
  using Clock = std::chrono::steady_clock;
  std::function<Clock::time_point()> now = Clock::now;
  std::mutex mutex;
  std::shared_ptr<TagJob> preview;
  std::shared_ptr<TagJob> current;
  std::atomic<int> stops_waiting{0};
  bool stopping = false;
  void request_stop();
  // As in DeviceConfigStore. Ends what may not go on.
  void set_cloud_allowed(
      holder::platform::Db& db,
      const std::optional<std::string>& project,
      std::optional<bool> allowed
  );
  bool active(const std::string& id);
};

} // namespace holder::api
