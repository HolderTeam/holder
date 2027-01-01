// Adding a device to Home from this one (#1014): the daemon runs home/ShareHome.h's side with Home
// on a thread of its own, and a window follows it.
//
// NOTHING MAY TURN THIS ON YET, except to work on it. First, the fixes for the security review on
// #1014 have to be checked.
#pragma once

#include "git/GitCredentialProvider.h"
#include "home/AddDevice.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::home {

enum class InvitationStatus {
  Starting,
  WaitingForDevice,
  WaitingForNumber,
  Sending, // or still checking the number
  Sent,
  Cancelled,
  Expired,
  WrongNumbers,
  TwoDevices,
  Failed,
};

struct InvitationProgress {
  std::string id;
  InvitationStatus status = InvitationStatus::Starting;
  std::string code; // empty before there is one, and once it's over
  std::optional<HomeToCompare> home; // none before there is a code
  std::string device_name;
  bool wrong_number = false;
  std::optional<long long> expires_at;
  std::string message; // for the person
};

// Whether HOLDER_UNREVIEWED_ADD_DEVICE=1 turned it on.
bool adding_devices_is_on();

struct DeviceInvitationOptions {
  std::filesystem::path db_path;
  std::filesystem::path folder; // for its messages, which it removes again
  // Makes the credentials for one attempt. Without it, Git uses its default.
  std::function<std::shared_ptr<git::GitCredentialProvider>()> credentials = {};
  std::function<long long()> now = {}; // seconds since the Unix epoch; the system clock by default
  std::chrono::milliseconds check_every = std::chrono::seconds(3);
};

// Safe to use from several threads. None of it waits for the network.
class DeviceInvitations {
 public:
  explicit DeviceInvitations(DeviceInvitationOptions options);
  // Waits for the operation going on, and doesn't start others. The next code clears what's left.
  ~DeviceInvitations();
  DeviceInvitations(const DeviceInvitations&) = delete;
  DeviceInvitations& operator=(const DeviceInvitations&) = delete;

  // An attempt still going on is returned as it is.
  InvitationProgress start();
  // The latest attempt, if it's this one.
  std::optional<InvitationProgress> progress(std::string_view id) const;
  // False when it isn't waiting for a number.
  bool type_number(std::string_view id, const std::string& number);
  // Leaves alone one that is over. One still sending ends by itself: it may be too late to stop it.
  void cancel(std::string_view id);

 private:
  class Attempt;

  DeviceInvitationOptions options_;
  mutable std::mutex mutex_;
  // The latest is last. Earlier ones may still be clearing up.
  std::vector<std::shared_ptr<Attempt>> attempts_;
};

} // namespace holder::home
