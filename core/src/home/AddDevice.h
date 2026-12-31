#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// How a person's new device gets Home's key from one that has it (#1014). Only the exchange: what
// each side says, and when it says no more. Carrying the messages, noting the device in Home and
// asking the person belong to the callers.
//
//   The device with Home shows a code.               code()
//   The new one scans it and asks to join.           request()
//   The first makes a number for whoever asked.      receive_request()
//   The new one shows that number.                   receive_number()
//   The person types it on the first, which only
//   then sends what opens Home.                      confirm()
//   The new one opens Home.                          receive_home()
//
// The messages go through a Git server that may read, keep, hold back, repeat or forge them, and
// whose owner may have a photo of the code. What they still can't do is have the person type a
// number that was made for another device, which is what sends Home's key.
namespace holder::home {

inline constexpr long long kCodeLastsSeconds = 600;
inline constexpr int kNumberTries = 3;

// Bytes that are erased when they're done with, and never copied.
class SecretBytes {
 public:
  SecretBytes() = default;
  ~SecretBytes() { erase(); }
  SecretBytes(SecretBytes&& other) noexcept;
  SecretBytes& operator=(SecretBytes&& other) noexcept;
  SecretBytes(const SecretBytes&) = delete;
  SecretBytes& operator=(const SecretBytes&) = delete;
  void erase();
  unsigned char* fill();
  // Throws std::logic_error when there's nothing in it: erased bytes are a key anybody could use.
  const unsigned char* data() const;
  static constexpr std::size_t size() { return 32; }

 private:
  std::array<unsigned char, 32> bytes_{};
  bool filled_ = false;
};

// What the code tells a new device, besides its secrets.
struct HomeToJoin {
  std::string address; // Home's Git address, without any password.
  // Its SSH server's keys, as "ssh-ed25519 AAAA...". For a device that has never had a key for that
  // server. Whole ones, as libgit2 has to know a kind of key before it asks a server for it.
  std::vector<std::string> server_keys;
};

// The side that has Home. One for each code; it does nothing more once the code has ended.
class DeviceInvitation {
 public:
  // Throws std::invalid_argument for an address another device can't use.
  DeviceInvitation(HomeToJoin home, long long now);
  DeviceInvitation(const DeviceInvitation&) = delete;
  DeviceInvitation& operator=(const DeviceInvitation&) = delete;

  // For a QR code. Empty once the code has ended. Whoever has it can ask to join.
  const std::string& code() const { return code_; }
  // Names the exchange on the Git server. It isn't secret.
  const std::string& id() const { return id_; }

  enum class Request {
    Answered, // [answer] is for the device that asked.
    NotValid, // Not from anyone with the code. Nothing has changed.
    Ended, // The code is no longer good, or this second device has just ended it.
  };
  // The same request can come more than once, and gets the same answer.
  Request receive_request(const std::string& message, std::string& answer, long long now);
  // What the device that asked calls itself. Anyone can choose any name, and it's empty when there
  // is nothing to show, so say something else then.
  const std::string& device_name() const { return device_name_; }

  enum class Typed {
    Right, // [message] opens Home for the device that asked. The code has now ended.
    Wrong, // They can try again.
    NotANumber, // Not six digits, which doesn't count as a try.
    Ended,
  };
  // [opens_home] is sent only for the right number. Note the device in Home first: stopping between
  // the two must never leave one that can open Home and isn't listed. It gives [message] only once,
  // so keep it until it has been sent.
  Typed confirm(
      const std::string& typed,
      const std::string& opens_home,
      std::string& message,
      long long now
  );

  // When the person closes the code.
  void end();
  bool ended(long long now);

 private:
  std::string code_;
  std::string id_;
  long long made_at_;
  long long latest_;
  bool ended_ = false;
  SecretBytes private_key_;
  std::array<unsigned char, 32> public_key_{};
  SecretBytes secret_;

  std::string request_; // The one that was answered.
  std::string answer_;
  std::string device_name_;
  SecretBytes shared_;
  std::string number_;
  int tries_ = 0;
};

// The new device's side.
class DeviceJoining {
 public:
  // Throws std::invalid_argument for what isn't one of these codes.
  explicit DeviceJoining(const std::string& code);
  DeviceJoining(const DeviceJoining&) = delete;
  DeviceJoining& operator=(const DeviceJoining&) = delete;

  // Where it would join. The person must agree to this before request(): the code may be somebody
  // else's, and what is on this device would move into their Home.
  const HomeToJoin& home() const { return home_; }
  // The server in that address, with any port. Show this by itself: the rest of an address can be
  // made to look like another server's.
  const std::string& server() const { return server_; }
  const std::string& id() const { return id_; }

  // The same every time, whatever the name.
  const std::string& request(const std::string& device_name);
  // Six digits to show, or nothing for a message that isn't the answer to this device's request.
  std::optional<std::string> receive_number(const std::string& message);
  // What the other side gave confirm(), once. Nothing for any other message, before the number, or
  // after that.
  std::optional<std::string> receive_home(const std::string& message);

 private:
  HomeToJoin home_;
  std::string server_;
  std::string id_;
  std::string request_;
  std::string answer_;
  SecretBytes secret_;
  std::array<unsigned char, 32> their_public_key_{};
  std::string code_hash_;
  SecretBytes shared_;
  bool finished_ = false;
};

} // namespace holder::home
