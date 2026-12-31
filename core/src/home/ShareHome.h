#pragma once

#include "git/GitOps.h"
#include "git/RemoteGit.h"
#include "home/AddDevice.h"
#include "home/DeviceMessages.h"
#include "model/Project.h"
#include "platform/Db.h"

#include <filesystem>
#include <optional>
#include <string>

// Adding a device from start to finish (#1014): AddDevice.h's exchange, carried by
// DeviceMessages.h. What is said to waits for the network, and throws std::runtime_error when that
// fails. Trying again is always safe. Use each from one thread at a time.
//
// NOTHING MAY USE THIS YET. First, a person who knows cryptography has to check the exchange.
namespace holder::home {

// The side with Home, for one code.
class HomeInvitation {
 public:
  // Waits for the network. Clears what earlier codes left. [folder] is for this alone: it's made,
  // and removed again. Throws ConflictError without a Home, or for one that hasn't synced: the new
  // device gets everything through Home's repository.
  HomeInvitation(
      holder::platform::Db& db,
      holder::git::GitOps& git,
      holder::git::RemoteAccess access,
      std::filesystem::path folder,
      long long now
  );

  // For a QR code. Empty once it has ended.
  const std::string& code() const { return invitation_.code(); }
  // What the device that asked calls itself. It can be empty.
  const std::string& device_name() const { return invitation_.device_name(); }

  enum class Step {
    WaitingForDevice,
    WaitingForNumber, // A device has asked. The person types the number it shows.
    Sent, // It has what opens Home.
    Ended, // Too late, too many wrong numbers, or two devices with the same code.
  };
  // Looks for a device, and finishes what confirm() couldn't. Waits for the network. Call it every
  // few seconds.
  Step check(long long now);

  // The right number notes the device in Home, and then sends what opens Home. Waits for the
  // network only then. If either fails, this throws, and check() goes on from there.
  DeviceInvitation::Typed confirm(const std::string& typed, long long now);

  // When the person closes the code. Afterwards, clears the messages, except those a device was
  // sent and may still be reading. Waits for the network.
  void cancel();

 private:
  holder::platform::Db& db_;
  holder::git::GitOps& git_;
  holder::model::Project home_;
  DeviceInvitation invitation_;
  DeviceMessages messages_;
  std::string asked_; // The request that was answered.
  std::string number_; // Its answer, until it has been sent.
  std::string opens_home_; // The same for the last message.
  std::string device_id_; // Until the device is noted, which is before that is sent.
  bool sent_ = false;
};

// The new device's side.
class HomeJoining {
 public:
  // Throws std::invalid_argument for what isn't one of these codes. Uses no network.
  explicit HomeJoining(const std::string& code)
      : joining_(code) {}

  // The person must agree to this before ask(). See DeviceJoining.
  const HomeToJoin& home() const { return joining_.home(); }
  const std::string& server() const { return joining_.server(); }

  // Trusts Home's SSH server if this device never had a key for it and the code has the one it
  // shows, and then asks to join. Waits for the network. Throws ConflictError for a server that
  // shows another key. It can be repeated after an error, also with another way to sign in.
  void ask(
      holder::git::RemoteAccess access,
      std::filesystem::path folder,
      const std::string& device_name,
      long long now
  );

  // Six digits to show, once the other device has answered. Waits for the network until then.
  std::optional<std::string> number();

  // Once the number was typed: makes Home a project here, waiting for its first sync, and returns
  // it. Then sync it, and call use_home; home_to_finish has it until then. Nothing while the person
  // hasn't typed it. Waits for the network. Throws ConflictError if a different project has Home's
  // ID here.
  std::optional<holder::model::Project> receive(
      holder::platform::Db& db,
      holder::git::GitOps& git,
      const std::filesystem::path& projects_root,
      const std::filesystem::path& registry_path,
      long long now
  );

 private:
  DeviceJoining joining_;
  std::optional<DeviceMessages> messages_;
  std::string request_;
  std::optional<std::string> number_;
  std::optional<std::string> opens_home_; // Kept until Home is here.
};

} // namespace holder::home
