#include "api/support/UploadTurns.h"

#include <stdexcept>
#include <utility>

namespace holder::api::support {

UploadTurns::Turn::Turn(UploadTurns& turns, std::string location)
    : turns_(turns),
      location_(std::move(location)) {
  std::unique_lock lock(turns_.mutex_);
  turns_.changed_.wait(lock, [this] {
    const auto found = turns_.running_.find(location_);
    return turns_.silent_.contains(location_) || found == turns_.running_.end() ||
           found->second < kAtOnce;
  });
  if (turns_.silent_.contains(location_))
    throw std::runtime_error("Holder is stopping, and the storage location isn't answering.");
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

void UploadTurns::Turn::store_not_answering() {
  {
    const std::lock_guard lock(turns_.mutex_);
    if (!turns_.stopping_) return;
    turns_.silent_.insert(location_);
  }
  turns_.changed_.notify_all();
}

void UploadTurns::set_stopping(bool stopping) {
  const std::lock_guard lock(mutex_);
  stopping_ = stopping;
  silent_.clear();
}

std::size_t UploadTurns::running(const std::string& location) const {
  const std::lock_guard lock(mutex_);
  const auto found = running_.find(location);
  return found == running_.end() ? 0 : found->second;
}

} // namespace holder::api::support
