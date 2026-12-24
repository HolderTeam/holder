// Holder Messages: one file format (.holder) for anything one Holder sends to another. A message
// is a JSON envelope around a type's payload; see contract/interface/messages/models.py.
#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <stdexcept>
#include <string>

namespace holder::message {

inline constexpr const char* kRecoveryKey = "recovery.key";
inline constexpr const char* kDeviceRequest = "device.request";
inline constexpr const char* kFileExtension = ".holder";
// Every message Holder writes is far smaller; anything bigger isn't one.
inline constexpr std::size_t kMaxMessageBytes = 64 * 1024;

// A file that isn't a Holder Message this Holder can read. what() says why, for the person.
struct MessageInvalid : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Envelope {
  std::string id;
  std::string type;
  long long created_at = 0;
  std::optional<std::string> project_id;
  std::optional<std::string> project_name;
  std::optional<std::string> from_device;
  std::optional<std::string> in_reply_to;
  nlohmann::json payload;
};

// The message for [envelope], with a new ID when it has none. The payload goes in as it is.
std::string write(Envelope envelope);

// The envelope in [text]. Throws MessageInvalid for anything that isn't a message of a known
// version and type, or whose envelope is damaged. The payload is checked by its type's reader.
Envelope read(const std::string& text);

struct DeviceRequest {
  std::string public_key;
  std::optional<std::string> device_name;
  std::optional<std::string> repository;
};

// Whether [text] is exactly owner/repo. It goes into paths on the host, so nothing else may pass.
bool is_repository(const std::string& text);

// [request] checked and tidied: a complete OpenSSH public key without its comment, a device name
// and owner/repo of sensible length. Throws MessageInvalid otherwise.
DeviceRequest checked(DeviceRequest request);

nlohmann::json device_request_payload(const DeviceRequest& request);
DeviceRequest device_request_from(const nlohmann::json& payload);

// A file name for a message: its parts, made safe for any file system, ending .holder.
std::string file_name(std::initializer_list<std::optional<std::string>> parts);

} // namespace holder::message
