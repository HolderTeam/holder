#pragma once

#include <condition_variable>
#include <cstddef>
#include <map>
#include <mutex>
#include <string>

namespace holder::api::support {

// Lets a few uploads at a time go to each storage location, so that they don't share a slow
// connection between too many. A store that never answers holds up only its own.
class UploadTurns {
 public:
  static constexpr std::size_t kAtOnce = 4;

  // Held for as long as the upload runs.
  class Turn {
   public:
    Turn(UploadTurns& turns, std::string location);
    ~Turn();
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;

   private:
    UploadTurns& turns_;
    const std::string location_;
  };

  std::size_t running(const std::string& location) const;

 private:
  mutable std::mutex mutex_;
  std::condition_variable changed_;
  std::map<std::string, std::size_t> running_;
};

} // namespace holder::api::support
