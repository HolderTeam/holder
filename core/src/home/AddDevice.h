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
//   The new one scans it and asks to join, with the
//   hash of a random value.                          request()
//   The first answers with a random value.           receive_request()
//   The new one sends the value it had hashed, and
//   shows a number.                                  receive_answer()
//   The first checks that value against the hash,
//   and works out the same number.                   receive_value()
//   The person types it on the first, which only
//   then sends what opens Home.                      confirm()
//   The new one opens Home.                          receive_home()
//
// The messages go through a Git server that may read, keep, hold back, repeat or forge them, and
// whose owner may have a photo of the code. What they still can't do is have the person type a
// number that was made for another device, which is what sends Home's key. Nor can someone who also
// had the new device scan a code of their own, and stands between the two. The number comes from
// both values, both devices' keys and the code, so each side has another one. Nobody can choose
// theirs to match, as each value is settled before the other side's is known.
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
  // For the person to compare on both screens. That helps against a mistake, not against somebody
  // else's code, which can say anything.
  std::string computer = {}; // What the device that has Home calls itself, to show on one line.
  std::string home_code = {}; // The last 12 digits of Home's ID.
};

// What both sides show of it, so that it's the same on both.
struct HomeToCompare {
  std::string address;
  std::string server; // with any port
  std::optional<std::string> account; // whose it is on GitHub; nothing for another server
  std::optional<std::string> computer;
  std::optional<std::string> home_code; // in groups of four
};
HomeToCompare to_compare(const HomeToJoin& home);

// The side that has Home. One for each code; it does nothing more once the code has ended.
class DeviceInvitation {
 public:
  // Throws std::invalid_argument for an address another device can't use.
  DeviceInvitation(HomeToJoin home, long long now);
  DeviceInvitation(const DeviceInvitation&) = delete;
  DeviceInvitation& operator=(const DeviceInvitation&) = delete;

  // For a QR code. Empty once the code has ended. Whoever has it can ask to join.
  const std::string& code() const { return code_; }
  const HomeToJoin& home() const { return home_; }
  // Names the exchange on the Git server. It isn't secret.
  const std::string& id() const { return id_; }

  enum class Request {
    Answered, // From the device that asks. [answer] is for it.
    NotValid, // Not from anyone with the code. Nothing has changed.
    Ended, // The code is no longer good, or this second device has just ended it.
  };
  // The same request can come more than once, and gets the same answer.
  Request receive_request(const std::string& message, std::string& answer, long long now);
  // The value whose hash was in the request. Until it's here there's no number to type.
  Request receive_value(const std::string& message, long long now);
  bool has_number() const { return !number_.empty(); }
  // What the device that asked calls itself. Anyone can choose any name, and it's empty when there
  // is nothing to show, so say something else then.
  const std::string& device_name() const { return device_name_; }

  enum class Typed {
    Right, // [message] opens Home for the device that asked. The code has now ended.
    Wrong, // They can try again.
    NotANumber, // Not six digits, which doesn't count as a try.
    Ended,
  };
  // Whether confirm() would take it, without counting it as a try.
  bool is_number(const std::string& typed) const;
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
  void end() { end(Reason::Closed); }
  bool ended(long long now);
  enum class Reason { Closed, Sent, TooLate, ClockChanged, WrongNumbers, TwoDevices };
  // Only once it has ended.
  Reason reason() const { return reason_; }

 private:
  void end(Reason reason);

  HomeToJoin home_;
  std::string code_;
  std::string id_;
  long long made_at_;
  long long latest_;
  bool ended_ = false;
  Reason reason_ = Reason::Closed;
  SecretBytes private_key_;
  std::array<unsigned char, 32> public_key_{};
  SecretBytes secret_;
  std::string code_hash_;

  std::string request_; // The one that was answered.
  std::array<unsigned char, 32> their_public_key_{};
  std::string value_hash_;
  std::string answer_;
  std::string value_message_;
  std::string device_name_;
  SecretBytes value_;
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
  bool is_for(const std::string& code) const;

  // The same every time, whatever the name.
  const std::string& request(const std::string& device_name);
  // The value to send for the answer to this device's request, the same every time. Nothing for any
  // other message. If the other side gives a second answer, this ends.
  std::optional<std::string> receive_answer(const std::string& message);
  // Six digits, once there was an answer. Show them only after the value was sent.
  const std::string& number() const { return number_; }
  // What the other side gave confirm(), once. Nothing for any other message, before the number, or
  // after that.
  std::optional<std::string> receive_home(const std::string& message);
  // Home is open, or never will be with this code.
  bool ended() const { return ended_; }

 private:
  HomeToJoin home_;
  std::string server_;
  std::string id_;
  std::string request_;
  std::string answer_;
  std::string value_message_;
  std::string number_;
  SecretBytes secret_;
  std::array<unsigned char, 32> public_key_{};
  std::array<unsigned char, 32> their_public_key_{};
  std::string code_hash_;
  SecretBytes value_;
  SecretBytes shared_;
  bool ended_ = false;
};

} // namespace holder::home
