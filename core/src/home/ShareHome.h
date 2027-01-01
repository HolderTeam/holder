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
// NOTHING MAY USE THIS YET, except to work on it. First, the fixes for the security review on #1014
// have to be checked.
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
  // What the code says of Home, to show next to it.
  HomeToCompare home() const { return to_compare(invitation_.home()); }
  // What the device that asked calls itself. It can be empty.
  const std::string& device_name() const { return invitation_.device_name(); }

  enum class Step {
    WaitingForDevice, // Also while one that asked still has a message to send.
    WaitingForNumber, // A device has asked. The person types the number it shows.
    Sent, // It has what opens Home.
    Ended, // See reason().
  };
  DeviceInvitation::Reason reason() const { return invitation_.reason(); }
  // The device may have what opens Home already.
  bool is_sending() const { return listed_ && !opens_home_.empty(); }
  // Looks for a device, and finishes what confirm() couldn't. Waits for the network. Call it every
  // few seconds.
  Step check(long long now);

  // The right number notes the device in Home, syncs that so that the person's other devices list
  // it too, and only then sends what opens Home. Waits for the network only then. If any of it
  // fails, this throws, and check() goes on from there.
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
  std::string answer_; // For it, until that has been sent.
  std::string opens_home_; // The same for the last message.
  std::string device_id_; // Until the device is noted, which is before that is sent.
  std::string without_key_; // The device that is noted, until Home's key may have gone to it.
  long long noted_at_ = 0;
  bool listed_ = false; // The server has that note.
  bool sent_ = false;
};

// The new device's side.
class HomeJoining {
 public:
  // Throws std::invalid_argument for what isn't one of these codes. Uses no network.
  explicit HomeJoining(const std::string& code)
      : joining_(code) {}
  ~HomeJoining();
  HomeJoining(const HomeJoining&) = delete;
  HomeJoining& operator=(const HomeJoining&) = delete;

  // The person must agree to this before ask(). See DeviceJoining.
  const HomeToJoin& home() const { return joining_.home(); }
  const std::string& server() const { return joining_.server(); }
  bool is_for(const std::string& code) const { return joining_.is_for(code); }

  // Trusts Home's SSH server if this device never had a key for it and the server proves to have
  // one that is in the code, and then asks to join. Waits for the network. Throws ConflictError for
  // a server that shows another key. It can be repeated after an error, also with another way to
  // sign in.
  void ask(
      holder::git::RemoteAccess access,
      std::filesystem::path folder,
      const std::string& device_name,
      long long now
  );

  // Six digits to show, once the other device has answered and can work them out too. Waits for the
  // network until then. Throws ConflictError if there was a second answer.
  std::optional<std::string> number();

  // Whether what opens Home has come, as it does once the number was typed. Waits for the network
  // until then.
  bool has_arrived();

  // Once the number was typed: makes Home a project here, waiting for its first sync, and returns
  // it. Then sync it, and call use_home; home_to_finish has it until then. Nothing while the person
  // hasn't typed it. Waits for the network. Throws ConflictError if a different project has Home's
  // ID here, or a different key: a code can come from anybody, and never replaces a key.
  std::optional<holder::model::Project> receive(
      holder::platform::Db& db,
      holder::git::GitOps& git,
      const std::filesystem::path& projects_root,
      const std::filesystem::path& registry_path,
      long long now
  );

 private:
  // What came for this device. Sends its value once there's an answer.
  std::optional<std::string> look();

  DeviceJoining joining_;
  std::optional<DeviceMessages> messages_;
  std::string request_;
  long long asked_at_ = 0;
  bool value_sent_ = false;
  std::optional<std::string> opens_home_; // Kept until Home is here.
};

} // namespace holder::home
