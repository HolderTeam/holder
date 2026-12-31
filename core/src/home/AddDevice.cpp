#include "home/AddDevice.h"

#include "git/RemoteAddress.h"
#include "message/SshPublicKey.h"
#include "text/Unicode.h"

#include <nlohmann/json.hpp>
#include <sodium.h>
#include <utf8proc.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace holder::home {
namespace {

using nlohmann::json;
using PublicKey = std::array<unsigned char, crypto_kx_PUBLICKEYBYTES>;

static_assert(SecretBytes::size() == crypto_kx_SECRETKEYBYTES);
static_assert(SecretBytes::size() == crypto_kx_SESSIONKEYBYTES);
static_assert(SecretBytes::size() == crypto_generichash_KEYBYTES);
static_assert(SecretBytes::size() == crypto_kdf_KEYBYTES);
static_assert(SecretBytes::size() == crypto_aead_xchacha20poly1305_ietf_KEYBYTES);

// Changing anything about the messages changes these.
constexpr int kVersion = 1;
constexpr std::string_view kLabel = "holder add device 1";
constexpr const char* kKeyContext = "HldrAddD";
static_assert(std::string_view(kKeyContext).size() == crypto_kdf_CONTEXTBYTES);

constexpr std::size_t kIdBytes = 16;
constexpr std::size_t kLongestCode = 4096;
constexpr std::size_t kLongestName = 100;
// Every message of a kind is as long as the others, so that its length says nothing.
constexpr std::size_t kRequestText = 128;
constexpr std::size_t kNumberText = 16;
constexpr std::size_t kHomeText = 8192;
constexpr std::size_t kNumberDigits = 6;

// Each message has a key of its own.
enum class Message { Request = 1, Number = 2, Home = 3 };

void require_sodium() {
  if (sodium_init() < 0) throw std::runtime_error("libsodium couldn't start");
}

const unsigned char* bytes(std::string_view text) {
  return reinterpret_cast<const unsigned char*>(text.data());
}

std::string_view view(const unsigned char* data, std::size_t size) {
  return {reinterpret_cast<const char*>(data), size};
}

void erase(std::string& text) {
  sodium_memzero(text.data(), text.size());
  text.clear();
}

std::string encoded(const unsigned char* data, std::size_t size) {
  constexpr int variant = sodium_base64_VARIANT_URLSAFE_NO_PADDING;
  std::string out(sodium_base64_encoded_len(size, variant), '\0');
  sodium_bin2base64(out.data(), out.size(), data, size, variant);
  out.pop_back(); // Its terminator.
  return out;
}

void decode(const json& from, unsigned char* to, std::size_t size) {
  const auto& text = from.get_ref<const std::string&>();
  std::size_t read = 0;
  const char* end = nullptr;
  constexpr int variant = sodium_base64_VARIANT_URLSAFE_NO_PADDING;
  if (sodium_base642bin(to, size, text.data(), text.size(), nullptr, &read, &end, variant) != 0 ||
      read != size || end != text.data() + text.size())
    throw std::invalid_argument("not a whole code");
}

std::string hash(std::string_view text) {
  std::string out(crypto_generichash_BYTES, '\0');
  crypto_generichash(
      reinterpret_cast<unsigned char*>(out.data()),
      out.size(),
      bytes(text),
      text.size(),
      nullptr,
      0
  );
  return out;
}

bool only(std::string_view text, std::string_view also) {
  return std::ranges::all_of(text, [&](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           also.find(c) != std::string_view::npos;
  });
}

// The server an address reaches, with any port. Nothing for one of the device's own folders, or for
// an address that programs or people could take for another server's: a code can come from anybody.
std::optional<std::string> server_of(const std::string& address) {
  if (address.size() > 1024 || !std::ranges::all_of(address, [](unsigned char c) {
        return c > ' ' && c < 0x7F;
      }))
    return std::nullopt;
  const bool web = address.starts_with("https://") || address.starts_with("http://");
  if (!web && !holder::git::ssh_server(address)) return std::nullopt;
  std::string_view server = address;
  if (const auto scheme = server.find("://"); scheme != std::string_view::npos) {
    server.remove_prefix(scheme + 3);
    server = server.substr(0, server.find('/'));
  } else {
    server = server.substr(0, server.find(':'));
  }
  if (const auto at = server.find('@'); at != std::string_view::npos) {
    const auto user = server.substr(0, at);
    if (web || user.empty() || user.starts_with('-') || !only(user, "._-")) return std::nullopt;
    server.remove_prefix(at + 1);
  }
  auto host = server;
  std::string_view port;
  if (server.starts_with('[')) {
    const auto end = server.find(']');
    if (end == std::string_view::npos) return std::nullopt;
    host = server.substr(1, end - 1);
    port = server.substr(end + 1);
    if (!only(host, web ? ":." : ":.%")) return std::nullopt;
  } else {
    if (const auto colon = server.find(':'); colon != std::string_view::npos) {
      host = server.substr(0, colon);
      port = server.substr(colon);
    }
    if (!only(host, "._-")) return std::nullopt;
  }
  if (host.empty() || host.starts_with('-')) return std::nullopt;
  if (!port.empty() && (port.size() < 2 || port.size() > 6 || port[0] != ':' ||
                        !std::ranges::all_of(port.substr(1), [](char c) {
                          return c >= '0' && c <= '9';
                        })))
    return std::nullopt;
  return std::string(server);
}

bool is_server_key(const std::string& text) {
  const auto space = text.find(' ');
  return space != std::string::npos && holder::message::is_complete_ssh_key(
                                           std::string_view(text).substr(0, space),
                                           std::string_view(text).substr(space + 1)
                                       );
}

std::string require_server(const HomeToJoin& home) {
  auto server = server_of(home.address);
  if (!server || home.server_keys.size() > 8 ||
      !std::ranges::all_of(home.server_keys, is_server_key))
    throw std::invalid_argument("not a Home another device can reach");
  return *server;
}

// A name to show on one line. The device chose it, so anything that could hide or reorder the text
// around it is left out. Nothing is left of a name that would look empty.
std::string plain_name(const std::string& name) {
  std::string out;
  bool visible = false;
  for (std::size_t i = 0; i < name.size();) {
    utf8proc_int32_t character = 0;
    const auto length = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t*>(name.data()) + i,
        static_cast<utf8proc_ssize_t>(name.size() - i),
        &character
    );
    if (length <= 0) {
      ++i;
      continue;
    }
    const auto size = static_cast<std::size_t>(length);
    if (out.size() + size > kLongestName) break;
    switch (utf8proc_category(character)) {
    case UTF8PROC_CATEGORY_CC:
    case UTF8PROC_CATEGORY_CF:
    case UTF8PROC_CATEGORY_ZL:
    case UTF8PROC_CATEGORY_ZP:
    case UTF8PROC_CATEGORY_CO:
    case UTF8PROC_CATEGORY_CN:
      break;
    case UTF8PROC_CATEGORY_ZS:
    case UTF8PROC_CATEGORY_MN:
    case UTF8PROC_CATEGORY_MC:
    case UTF8PROC_CATEGORY_ME:
      out.append(name, i, size);
      break;
    default:
      // Letters and a symbol that are blank: Hangul fillers and Braille without dots.
      if (character == 0x115F || character == 0x1160 || character == 0x3164 ||
          character == 0xFFA0 || character == 0x2800)
        break;
      out.append(name, i, size);
      visible = true;
    }
    i += size;
  }
  if (!visible) out.clear();
  return out;
}

// The key both sides now have, and nobody else: it takes one of the two private keys as well as the
// code's secret. It holds only for this code, as a whole, and this new device's key.
SecretBytes combine(
    const SecretBytes& to_new_device,
    const SecretBytes& from_new_device,
    const PublicKey& new_device,
    const std::string& code_hash,
    const SecretBytes& secret
) {
  SecretBytes shared;
  crypto_generichash_state state;
  crypto_generichash_init(&state, secret.data(), SecretBytes::size(), SecretBytes::size());
  // All but the first have a fixed length, and that one never changes.
  crypto_generichash_update(&state, bytes(kLabel), kLabel.size());
  crypto_generichash_update(&state, to_new_device.data(), SecretBytes::size());
  crypto_generichash_update(&state, from_new_device.data(), SecretBytes::size());
  crypto_generichash_update(&state, new_device.data(), new_device.size());
  crypto_generichash_update(&state, bytes(code_hash), code_hash.size());
  crypto_generichash_final(&state, shared.fill(), SecretBytes::size());
  sodium_memzero(&state, sizeof state);
  return shared;
}

SecretBytes key_for(Message message, const SecretBytes& shared) {
  SecretBytes key;
  crypto_kdf_derive_from_key(
      key.fill(),
      SecretBytes::size(),
      static_cast<std::uint64_t>(message),
      kKeyContext,
      shared.data()
  );
  return key;
}

// [before] is every message that led to this one.
std::string lock(
    Message message,
    const SecretBytes& shared,
    std::string_view text,
    std::size_t length,
    const std::string& before
) {
  if (text.size() >= length) throw std::invalid_argument("too much for one message");
  // Its full size from the start, as growing it would leave a copy behind in freed memory.
  std::string filled(length, '\0');
  text.copy(filled.data(), text.size());
  std::size_t padded = 0;
  sodium_pad(&padded, reinterpret_cast<unsigned char*>(filled.data()), text.size(), length, length);
  constexpr std::size_t nonce = crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
  std::string out(nonce + length + crypto_aead_xchacha20poly1305_ietf_ABYTES, '\0');
  auto* const start = reinterpret_cast<unsigned char*>(out.data());
  randombytes_buf(start, nonce);
  const auto key = key_for(message, shared);
  const auto context = hash(before);
  crypto_aead_xchacha20poly1305_ietf_encrypt(
      start + nonce,
      nullptr,
      bytes(filled),
      filled.size(),
      bytes(context),
      context.size(),
      nullptr,
      start,
      key.data()
  );
  erase(filled);
  return out;
}

std::optional<std::string> unlock(
    Message message,
    const SecretBytes& shared,
    std::string_view locked,
    std::size_t length,
    const std::string& before
) {
  constexpr std::size_t nonce = crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
  if (locked.size() != nonce + length + crypto_aead_xchacha20poly1305_ietf_ABYTES)
    return std::nullopt;
  std::string text(length, '\0');
  const auto key = key_for(message, shared);
  const auto context = hash(before);
  std::size_t size = 0;
  if (crypto_aead_xchacha20poly1305_ietf_decrypt(
          reinterpret_cast<unsigned char*>(text.data()),
          nullptr,
          nullptr,
          bytes(locked) + nonce,
          locked.size() - nonce,
          bytes(context),
          context.size(),
          bytes(locked),
          key.data()
      ) != 0 ||
      sodium_unpad(&size, bytes(text), text.size(), length) != 0)
    return std::nullopt;
  text.resize(size);
  return text;
}

} // namespace

SecretBytes::SecretBytes(SecretBytes&& other) noexcept
    : bytes_(other.bytes_),
      filled_(other.filled_) {
  other.erase();
}

SecretBytes& SecretBytes::operator=(SecretBytes&& other) noexcept {
  if (this != &other) {
    bytes_ = other.bytes_;
    filled_ = other.filled_;
    other.erase();
  }
  return *this;
}

void SecretBytes::erase() {
  sodium_memzero(bytes_.data(), bytes_.size());
  filled_ = false;
}

unsigned char* SecretBytes::fill() {
  filled_ = true;
  return bytes_.data();
}

const unsigned char* SecretBytes::data() const {
  if (!filled_) throw std::logic_error("a secret was used after it was erased");
  return bytes_.data();
}

DeviceInvitation::DeviceInvitation(HomeToJoin home, long long now)
    : made_at_(now),
      latest_(now) {
  require_sodium();
  home.address = holder::git::remote_for_sharing(home.address).value_or("");
  require_server(home);
  crypto_kx_keypair(public_key_.data(), private_key_.fill());
  randombytes_buf(secret_.fill(), SecretBytes::size());
  std::array<unsigned char, kIdBytes> id{};
  randombytes_buf(id.data(), id.size());
  id_ = encoded(id.data(), id.size());
  auto code = json{
      {"holder_add_device", kVersion},
      {"id", id_},
      {"key", encoded(public_key_.data(), public_key_.size())},
      {"secret", encoded(secret_.data(), SecretBytes::size())},
      {"home", home.address},
  };
  if (!home.server_keys.empty()) code["server"] = home.server_keys;
  code_ = code.dump();
  erase(code["secret"].get_ref<std::string&>());
}

DeviceInvitation::Request DeviceInvitation::receive_request(
    const std::string& message,
    std::string& answer,
    long long now
) {
  answer.clear();
  if (ended(now)) return Request::Ended;
  if (!request_.empty() && message == request_) {
    answer = answer_;
    return Request::Answered;
  }
  PublicKey theirs{};
  if (message.size() <= theirs.size()) return Request::NotValid;
  std::copy_n(bytes(message), theirs.size(), theirs.begin());
  SecretBytes from_them;
  SecretBytes to_them;
  // Refuses a key that would give the same result whatever ours is.
  if (crypto_kx_server_session_keys(
          from_them.fill(),
          to_them.fill(),
          public_key_.data(),
          private_key_.data(),
          theirs.data()
      ) != 0)
    return Request::NotValid;
  auto shared = combine(to_them, from_them, theirs, hash(code_), secret_);
  const auto name = unlock(
      Message::Request,
      shared,
      std::string_view(message).substr(theirs.size()),
      kRequestText,
      ""
  );
  if (!name) return Request::NotValid;
  // Somebody else has the code too, and there's no telling which of them is the person's.
  if (!request_.empty()) {
    end();
    return Request::Ended;
  }
  shared_ = std::move(shared);
  request_ = message;
  device_name_ = plain_name(*name);
  number_ = std::to_string(randombytes_uniform(1'000'000));
  number_.insert(0, kNumberDigits - number_.size(), '0');
  answer_ = lock(Message::Number, shared_, number_, kNumberText, request_);
  answer = answer_;
  return Request::Answered;
}

DeviceInvitation::Typed DeviceInvitation::confirm(
    const std::string& typed,
    const std::string& opens_home,
    std::string& message,
    long long now
) {
  message.clear();
  if (ended(now)) return Typed::Ended;
  std::string digits;
  std::ranges::copy_if(typed, std::back_inserter(digits), [](char c) {
    return c != ' ';
  });
  if (digits.size() != kNumberDigits || !std::ranges::all_of(digits, [](char c) {
        return c >= '0' && c <= '9';
      }))
    return Typed::NotANumber;
  // Without a request there's no number, so nothing typed can be right.
  if (number_.empty() || sodium_memcmp(digits.data(), number_.data(), kNumberDigits) != 0) {
    if (++tries_ < kNumberTries) return Typed::Wrong;
    end();
    return Typed::Ended;
  }
  message = lock(Message::Home, shared_, opens_home, kHomeText, request_ + answer_);
  end();
  return Typed::Right;
}

void DeviceInvitation::end() {
  ended_ = true;
  private_key_.erase();
  secret_.erase();
  shared_.erase();
  erase(number_);
  erase(code_);
}

bool DeviceInvitation::ended(long long now) {
  // A clock that was put back would make the code last longer.
  if (!ended_ && (now < latest_ || now - made_at_ >= kCodeLastsSeconds)) end();
  latest_ = now;
  return ended_;
}

DeviceJoining::DeviceJoining(const std::string& code) {
  require_sodium();
  if (code.size() > kLongestCode) throw std::invalid_argument("not one of Holder's codes");
  auto parsed = json::parse(code, nullptr, false);
  if (!parsed.is_object() || parsed.value("holder_add_device", json()) != kVersion)
    throw std::invalid_argument("not one of Holder's codes for adding a device");
  try {
    std::array<unsigned char, kIdBytes> id{};
    decode(parsed.at("id"), id.data(), id.size());
    id_ = encoded(id.data(), id.size());
    decode(parsed.at("key"), their_public_key_.data(), their_public_key_.size());
    decode(parsed.at("secret"), secret_.fill(), SecretBytes::size());
    erase(parsed.at("secret").get_ref<std::string&>());
    home_.address = parsed.at("home").get<std::string>();
    home_.server_keys = parsed.value("server", std::vector<std::string>{});
  } catch (const json::exception&) {
    throw std::invalid_argument("not a whole code");
  }
  server_ = require_server(home_);
  code_hash_ = hash(code);
}

const std::string& DeviceJoining::request(const std::string& device_name) {
  if (!request_.empty()) return request_;
  PublicKey ours{};
  SecretBytes private_key;
  crypto_kx_keypair(ours.data(), private_key.fill());
  SecretBytes from_them;
  SecretBytes to_them;
  if (crypto_kx_client_session_keys(
          from_them.fill(),
          to_them.fill(),
          ours.data(),
          private_key.data(),
          their_public_key_.data()
      ) != 0)
    throw std::invalid_argument("not a whole code");
  shared_ = combine(from_them, to_them, ours, code_hash_, secret_);
  secret_.erase();
  request_ = std::string(view(ours.data(), ours.size())) +
             lock(
                 Message::Request,
                 shared_,
                 holder::text::utf8_prefix(device_name, kLongestName),
                 kRequestText,
                 ""
             );
  return request_;
}

std::optional<std::string> DeviceJoining::receive_number(const std::string& message) {
  if (finished_ || request_.empty() || (!answer_.empty() && message != answer_))
    return std::nullopt;
  auto number = unlock(Message::Number, shared_, message, kNumberText, request_);
  if (number) answer_ = message;
  return number;
}

std::optional<std::string> DeviceJoining::receive_home(const std::string& message) {
  if (finished_ || answer_.empty()) return std::nullopt;
  auto opens_home = unlock(Message::Home, shared_, message, kHomeText, request_ + answer_);
  if (opens_home) {
    finished_ = true;
    shared_.erase();
  }
  return opens_home;
}

} // namespace holder::home
