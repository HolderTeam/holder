#include "api/support/UploadTurns.h"

#include <utility>

namespace holder::api::support {

UploadTurns::Turn::Turn(UploadTurns& turns, std::string location)
    : turns_(turns),
      location_(std::move(location)) {
  std::unique_lock lock(turns_.mutex_);
  turns_.changed_.wait(lock, [this] {
    const auto found = turns_.running_.find(location_);
    return found == turns_.running_.end() || found->second < kAtOnce;
  });
  ++turns_.running_[location_];
}

UploadTurns::Turn::~Turn() {
  {
    const std::lock_guard lock(turns_.mutex_);
    const auto found = turns_.running_.find(location_);
    if (--found->second == 0) turns_.running_.erase(found);
  }
  turns_.changed_.notify_all();
}

std::size_t UploadTurns::running(const std::string& location) const {
  const std::lock_guard lock(mutex_);
  const auto found = running_.find(location);
  return found == running_.end() ? 0 : found->second;
}

} // namespace holder::api::support
