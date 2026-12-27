#pragma once

#include <condition_variable>
#include <cstddef>
#include <map>
#include <mutex>
#include <set>
#include <string>

namespace holder::api::support {

// Lets a few uploads at a time go to each storage location, so that they don't share a slow
// connection between too many. A store that never answers holds up only its own.
class UploadTurns {
 public:
  static constexpr std::size_t kAtOnce = 4;

  // Held for as long as the upload runs. Throws instead once the daemon is stopping and this
  // location has failed, as the wait for a dead store could last many minutes.
  class Turn {
   public:
    Turn(UploadTurns& turns, std::string location);
    ~Turn();
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;

    // The store couldn't be reached.
    void store_failed();

   private:
    UploadTurns& turns_;
    const std::string location_;
  };

  std::size_t running(const std::string& location) const;

  // While stopping, the first failure at a location ends the wait of all the others there.
  void set_stopping(bool stopping);

 private:
  mutable std::mutex mutex_;
  std::condition_variable changed_;
  std::map<std::string, std::size_t> running_;
  bool stopping_ = false;
  std::set<std::string> failed_; // Since stopping began.
};

} // namespace holder::api::support
