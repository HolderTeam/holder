#include "home/DeviceMessages.h"

#include <sodium.h>

#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace holder::home {
namespace {

constexpr const char* kExchanges = "refs/holder/join";
constexpr const char* kRequest = "/request";
constexpr long long kOldAfterSeconds = 60 * 60;
// Of a code's ID of 16 bytes, the hash of a request, and the longest kind of message.
constexpr std::size_t kLongestName = std::string_view("join/").size() + 22 + 1 + 32 +
                                     std::string_view(kRequest).size();

// Where one device's messages are. Named after its request, so no two devices share one.
std::string place_of(const std::string& request) {
  if (sodium_init() < 0) throw std::runtime_error("libsodium couldn't start");
  std::array<unsigned char, 16> hash{};
  crypto_generichash(
      hash.data(),
      hash.size(),
      reinterpret_cast<const unsigned char*>(request.data()),
      request.size(),
      nullptr,
      0
  );
  std::string out(hash.size() * 2 + 1, '\0');
  sodium_bin2hex(out.data(), out.size(), hash.data(), hash.size());
  out.pop_back(); // Its terminator.
  return out;
}

std::string name_of(const std::string& request, DeviceMessages::Kind kind) {
  switch (kind) {
  case DeviceMessages::Kind::Answer:
    return place_of(request) + "/answer";
  case DeviceMessages::Kind::Value:
    return place_of(request) + "/value";
  case DeviceMessages::Kind::Home:
    break;
  }
  return place_of(request) + "/home";
}

} // namespace

DeviceMessages::DeviceMessages(
    std::filesystem::path folder,
    const std::string& home_address,
    const std::string& id,
    holder::git::RemoteAccess access
)
    : messages_(
          std::move(folder),
          home_address,
          std::string(kExchanges) + "/" + id,
          std::move(access)
      ) {}

void DeviceMessages::ask(const std::string& request, long long now) {
  messages_.send(place_of(request) + kRequest, request, now);
}

DeviceMessages::Answers DeviceMessages::answers_to(const std::string& request) {
  auto found = messages_.read(place_of(request));
  const auto text = [&](Kind kind) -> std::optional<std::string> {
    const auto message = found.find(name_of(request, kind));
    if (message == found.end()) return std::nullopt;
    return std::move(message->second.text);
  };
  return {text(Kind::Answer), text(Kind::Home)};
}

std::vector<DeviceMessages::Asked> DeviceMessages::asked() {
  std::vector<Asked> out;
  auto all = messages_.read_all();
  if (all.size() >= holder::git::kMostRefs)
    throw std::runtime_error("too many messages in this exchange to see every request");
  for (const auto& [name, message] : all) {
    if (!message || name != place_of(message->text) + kRequest) continue;
    const auto value = all.find(name_of(message->text, Kind::Value));
    out.push_back(
        {message->text,
         value != all.end() && value->second ? std::optional(value->second->text) : std::nullopt}
    );
  }
  return out;
}

void DeviceMessages::send(
    const std::string& request,
    Kind kind,
    const std::string& message,
    long long now
) {
  messages_.send(name_of(request, kind), message, now);
}

void DeviceMessages::remove() { messages_.remove_all(); }

void DeviceMessages::remove_old(
    std::filesystem::path folder,
    const std::string& home_address,
    holder::git::RemoteAccess access,
    long long now
) {
  // From one level up, to find something that is where the folder of exchanges should be.
  holder::git::RefMessages all(std::move(folder), home_address, "refs/holder", std::move(access));
  // As there can be more than one reading gives. Not for ever, if somebody keeps adding them.
  for (int i = 0; i < 100; ++i) {
    std::vector<std::string> old;
    // What reading can't get past: something where the folder should be, and on Windows a name that
    // makes a path too long.
    for (auto& name : all.names())
      if (name == "join" || (name.starts_with("join/") && name.size() > kLongestName))
        old.push_back(std::move(name));
    if (!old.empty()) {
      all.remove(old);
      continue;
    }
    decltype(all.read_all()) found;
    try {
      found = all.read_all("join");
    } catch (const holder::git::TransferTooBigError&) {
      // No exchange needs that much, and it stops every one. So all of it goes.
      for (auto& name : all.names())
        found.emplace(std::move(name), std::nullopt);
    }
    for (const auto& [name, message] : found) {
      if (!name.starts_with("join/")) continue;
      // One from the future was sent by a device whose clock is wrong.
      if (!message || message->sent_at < now - kOldAfterSeconds ||
          message->sent_at > now + kOldAfterSeconds)
        old.push_back(name);
    }
    if (old.empty()) return;
    all.remove(old);
  }
}

} // namespace holder::home
