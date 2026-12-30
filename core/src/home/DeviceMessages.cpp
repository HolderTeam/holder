#include "home/DeviceMessages.h"

#include <sodium.h>

#include <array>
#include <stdexcept>
#include <utility>

namespace holder::home {
namespace {

constexpr const char* kExchanges = "refs/holder/join";
constexpr const char* kRequest = "/request";
constexpr long long kOldAfterSeconds = 60 * 60;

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

std::string answer_name(const std::string& request, DeviceMessages::Answer kind) {
  return place_of(request) + (kind == DeviceMessages::Answer::Number ? "/number" : "/home");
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

std::optional<std::string> DeviceMessages::answer_to(const std::string& request, Answer kind) {
  auto found = messages_.read(place_of(request));
  const auto message = found.find(answer_name(request, kind));
  if (message == found.end()) return std::nullopt;
  return std::move(message->second.text);
}

std::vector<std::string> DeviceMessages::requests() {
  std::vector<std::string> out;
  auto all = messages_.read_all();
  if (all.size() >= holder::git::kMostRefs)
    throw std::runtime_error("too many messages in this exchange to see every request");
  for (auto& [name, message] : all)
    if (message && name == place_of(message->text) + kRequest)
      out.push_back(std::move(message->text));
  return out;
}

void DeviceMessages::answer(
    const std::string& request,
    Answer kind,
    const std::string& message,
    long long now
) {
  messages_.send(answer_name(request, kind), message, now);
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
    for (const auto& [name, message] : all.read_all()) {
      if (name != "join" && !name.starts_with("join/")) continue;
      // One from the future was sent by a device whose clock is wrong.
      if (name == "join" || !message || message->sent_at < now - kOldAfterSeconds ||
          message->sent_at > now + kOldAfterSeconds)
        old.push_back(name);
    }
    if (old.empty()) return;
    all.remove(old);
  }
}

} // namespace holder::home
