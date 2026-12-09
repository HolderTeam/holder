#include "message/HolderMessage.h"

#include "identity/Uuid.h"

#include <sodium.h>

#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <sstream>
#include <vector>

namespace holder::message {
namespace {

constexpr const char* kFormat = "holder-message";
constexpr int kVersion = 1;
constexpr std::size_t kMaxIdLength = 64;
constexpr std::size_t kMaxNameLength = 100;
constexpr std::size_t kMaxRepositoryLength = 200;

long long now_seconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch()
  )
      .count();
}

std::optional<std::string> optional_string(const nlohmann::json& object, const char* key) {
  const auto found = object.find(key);
  if (found == object.end() || found->is_null()) return std::nullopt;
  if (!found->is_string()) throw MessageInvalid(std::string("its ") + key + " isn't text");
  return found->get<std::string>();
}

std::string required_string(const nlohmann::json& object, const char* key) {
  auto value = optional_string(object, key);
  if (!value || value->empty()) throw MessageInvalid(std::string("it has no ") + key);
  return *value;
}

// Text a person will see, trimmed, with control characters dropped and its length capped.
std::optional<std::string> tidy(const std::optional<std::string>& text, std::size_t limit) {
  if (!text) return std::nullopt;
  std::string out;
  for (const char ch : *text) {
    const auto c = static_cast<unsigned char>(ch);
    if (c >= 0x20 && c != 0x7f) out.push_back(ch);
  }
  const auto first = out.find_first_not_of(' ');
  if (first == std::string::npos) return std::nullopt;
  out = out.substr(first, out.find_last_not_of(' ') - first + 1);
  if (out.size() > limit) throw MessageInvalid("a name in it is too long");
  return out;
}

std::uint32_t read_u32(const std::vector<unsigned char>& blob, std::size_t& at) {
  if (at + 4 > blob.size()) throw MessageInvalid("its key is cut off");
  const std::uint32_t value = (std::uint32_t{blob[at]} << 24) |
                              (std::uint32_t{blob[at + 1]} << 16) |
                              (std::uint32_t{blob[at + 2]} << 8) | std::uint32_t{blob[at + 3]};
  at += 4;
  return value;
}

std::vector<unsigned char> read_field(const std::vector<unsigned char>& blob, std::size_t& at) {
  const auto length = read_u32(blob, at);
  if (length > blob.size() - at) throw MessageInvalid("its key is cut off");
  std::vector<unsigned char> field(
      blob.begin() + static_cast<long>(at),
      blob.begin() + static_cast<long>(at + length)
  );
  at += length;
  return field;
}

// [line]'s key as "type base64", or MessageInvalid when it isn't a complete OpenSSH key.
std::string complete_key(const std::string& line) {
  std::istringstream words(line);
  std::string type, data;
  words >> type >> data;
  static const std::array<const char*, 6> types{
      "ssh-ed25519",
      "ssh-rsa",
      "ecdsa-sha2-nistp256",
      "ecdsa-sha2-nistp384",
      "ecdsa-sha2-nistp521",
      "sk-ssh-ed25519@openssh.com",
  };
  bool known = false;
  for (const auto* each : types)
    known = known || type == each;
  if (!known || data.empty()) throw MessageInvalid("it doesn't hold an SSH public key");
  if (sodium_init() < 0) throw MessageInvalid("its key can't be checked"); // LCOV_EXCL_LINE
  std::vector<unsigned char> blob(data.size());
  std::size_t length = 0;
  if (sodium_base642bin(
          blob.data(),
          blob.size(),
          data.c_str(),
          data.size(),
          nullptr,
          &length,
          nullptr,
          sodium_base64_VARIANT_ORIGINAL
      ) != 0)
    throw MessageInvalid("its key is damaged");
  blob.resize(length);
  std::size_t at = 0;
  const auto text = [](const std::vector<unsigned char>& field) {
    return std::string(field.begin(), field.end());
  };
  const auto require = [](bool ok) {
    if (!ok) throw MessageInvalid("its key is damaged");
  };
  require(text(read_field(blob, at)) == type);
  if (type == "ssh-ed25519") {
    require(read_field(blob, at).size() == 32);
  } else if (type == "sk-ssh-ed25519@openssh.com") {
    require(read_field(blob, at).size() == 32);
    require(!read_field(blob, at).empty()); // the application, such as ssh:
  } else if (type == "ssh-rsa") {
    require(!read_field(blob, at).empty()); // exponent
    require(!read_field(blob, at).empty()); // modulus
  } else {
    // ecdsa-sha2-<curve>: the curve's name again, then an uncompressed point of its size.
    const auto curve = type.substr(std::string("ecdsa-sha2-").size());
    require(text(read_field(blob, at)) == curve);
    const auto point = read_field(blob, at);
    const std::size_t size = curve == "nistp256" ? 65 : curve == "nistp384" ? 97 : 133;
    require(point.size() == size && point[0] == 4);
  }
  // Nothing may follow the key's own fields.
  require(at == blob.size());
  return type + " " + data;
}

bool is_repository(const std::string& text) {
  const auto slash = text.find('/');
  if (slash == std::string::npos || slash == 0 || slash + 1 == text.size()) return false;
  if (text.find('/', slash + 1) != std::string::npos) return false;
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if (!std::isalnum(c) && c != '-' && c != '_' && c != '.' && c != '/') return false;
  }
  return true;
}

} // namespace

std::string write(Envelope envelope) {
  if (envelope.id.empty()) envelope.id = holder::identity::uuid_v4();
  if (envelope.created_at == 0) envelope.created_at = now_seconds();
  nlohmann::json body = {
      {"format", kFormat},
      {"version", kVersion},
      {"id", envelope.id},
      {"type", envelope.type},
      {"created_at", envelope.created_at},
  };
  if (envelope.from_device) body["from"] = {{"device", *envelope.from_device}};
  if (envelope.project_id || envelope.project_name) {
    nlohmann::json project = nlohmann::json::object();
    if (envelope.project_id) project["id"] = *envelope.project_id;
    if (envelope.project_name) project["name"] = *envelope.project_name;
    body["project"] = std::move(project);
  }
  if (envelope.in_reply_to) body["in_reply_to"] = *envelope.in_reply_to;
  body["payload"] = std::move(envelope.payload);
  // Reserved for messages signed by a device key; none are yet.
  body["signature"] = nullptr;
  return body.dump(2) + "\n";
}

Envelope read(const std::string& text) {
  if (text.size() > kMaxMessageBytes) throw MessageInvalid("it is too big to be a Holder Message");
  const auto body = nlohmann::json::parse(text, nullptr, false);
  const auto is_message = [&] {
    if (body.is_discarded() || !body.is_object()) return false;
    const auto format = body.find("format");
    return format != body.end() && format->is_string() && *format == kFormat;
  };
  if (!is_message()) throw MessageInvalid("it isn't a Holder Message");
  const auto version = body.find("version");
  if (version == body.end() || !version->is_number_integer())
    throw MessageInvalid("it has no format version");
  if (version->get<long long>() != kVersion)
    throw MessageInvalid("it was made by a newer Holder: update Holder to open it");
  Envelope envelope;
  envelope.id = required_string(body, "id");
  if (envelope.id.size() > kMaxIdLength) throw MessageInvalid("its id is too long");
  envelope.type = required_string(body, "type");
  if (envelope.type != kRecoveryKey && envelope.type != kDeviceRequest)
    throw MessageInvalid(
        "it is a kind of message this Holder doesn't know: update Holder to open it"
    );
  const auto created = body.find("created_at");
  if (created == body.end() || !created->is_number_integer())
    throw MessageInvalid("it has no time it was made");
  envelope.created_at = created->get<long long>();
  if (const auto project = body.find("project"); project != body.end() && !project->is_null()) {
    if (!project->is_object()) throw MessageInvalid("its project is damaged");
    envelope.project_id = optional_string(*project, "id");
    envelope.project_name = tidy(optional_string(*project, "name"), kMaxNameLength);
  }
  if (const auto from = body.find("from"); from != body.end() && !from->is_null()) {
    if (!from->is_object()) throw MessageInvalid("its sender is damaged");
    envelope.from_device = tidy(optional_string(*from, "device"), kMaxNameLength);
  }
  envelope.in_reply_to = optional_string(body, "in_reply_to");
  const auto payload = body.find("payload");
  if (payload == body.end() || !payload->is_object()) throw MessageInvalid("it has no contents");
  envelope.payload = *payload;
  return envelope;
}

DeviceRequest checked(DeviceRequest request) {
  request.public_key = complete_key(request.public_key);
  request.device_name = tidy(request.device_name, kMaxNameLength);
  if (request.repository) {
    if (request.repository->size() > kMaxRepositoryLength || !is_repository(*request.repository))
      throw MessageInvalid("its repository isn't owner/repo");
  }
  return request;
}

nlohmann::json device_request_payload(const DeviceRequest& request) {
  nlohmann::json payload = {{"public_key", request.public_key}};
  if (request.device_name) payload["device_name"] = *request.device_name;
  if (request.repository) payload["repository"] = *request.repository;
  return payload;
}

DeviceRequest device_request_from(const nlohmann::json& payload) {
  return checked(DeviceRequest{
      required_string(payload, "public_key"),
      optional_string(payload, "device_name"),
      optional_string(payload, "repository"),
  });
}

std::string file_name(std::initializer_list<std::optional<std::string>> parts) {
  std::string name;
  for (const auto& part : parts) {
    if (!part || part->empty()) continue;
    std::string safe;
    for (const char ch : *part) {
      const auto c = static_cast<unsigned char>(ch);
      safe.push_back(std::isalnum(c) || c == '-' || c == '_' ? ch : '-');
    }
    if (!name.empty()) name += "-";
    name += safe.substr(0, 60);
  }
  return (name.empty() ? std::string("message") : name) + kFileExtension;
}

} // namespace holder::message
