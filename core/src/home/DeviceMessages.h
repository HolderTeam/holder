#pragma once

#include "git/RefMessages.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Carries what AddDevice.h says between the two devices, through Home's own Git repository. It
// checks nothing: anybody who can write there can leave, change or remove any of it.
namespace holder::home {

class DeviceMessages {
 public:
  enum class Kind { Answer, Value, Home };

  // For the exchange called [id]. [folder] is for this alone: it's made, and removed again.
  DeviceMessages(
      std::filesystem::path folder,
      const std::string& home_address,
      const std::string& id,
      holder::git::RemoteAccess access
  );

  // The new device's side. Both can be repeated, as after an error.
  void ask(const std::string& request, long long now);
  struct Answers {
    std::optional<std::string> answer;
    std::optional<std::string> home;
  };
  Answers answers_to(const std::string& request);

  // The side with Home. Each device that asks has its own place, so that none can hide another's
  // request: DeviceInvitation has to see them all. Throws when there's too much to be sure of that.
  struct Asked {
    std::string request;
    std::optional<std::string> value;
  };
  std::vector<Asked> asked();

  // Either side, for the messages after the request. It can be repeated.
  void send(const std::string& request, Kind kind, const std::string& message, long long now);

  // Everything of this exchange, from either side: once the new device has opened Home, or when
  // the code has ended without that.
  void remove();

  // What earlier exchanges left behind, as when a device was closed halfway through, and anything
  // else in their place that would stop a new one. Leaves alone any from the last hour, which
  // another device may be using. That goes by the clock of the device that sent it, and one with a
  // wrong clock would lose its exchange: call this only before showing a new code.
  static void remove_old(
      std::filesystem::path folder,
      const std::string& home_address,
      holder::git::RemoteAccess access,
      long long now
  );

 private:
  holder::git::RefMessages messages_;
};

} // namespace holder::home
