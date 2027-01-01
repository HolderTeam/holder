#include "home/AddDevice.h"

#include "git/GitHubAccount.h"
#include "git/RemoteAddress.h"
#include "message/SshPublicKey.h"
#include "text/Unicode.h"

#include <nlohmann/json.hpp>
#include <sodium.h>
#include <utf8proc.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <system_error>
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
constexpr int kVersion = 2;
constexpr std::string_view kLabel = "holder add device 2";
constexpr const char* kKeyContext = "HldrAddD";
static_assert(std::string_view(kKeyContext).size() == crypto_kdf_CONTEXTBYTES);

constexpr std::size_t kIdBytes = 16;
constexpr std::size_t kLongestCode = 4096;
constexpr std::size_t kLongestName = 100;
// Every message of a kind is as long as the others, so that its length says nothing.
constexpr std::size_t kRequestText = 160;
constexpr std::size_t kValueText = 48;
constexpr std::size_t kHomeText = 8192;
constexpr std::size_t kNumberDigits = 6;

// Each message has a key of its own.
enum class Message { Request = 1, Answer = 2, Value = 3, Home = 4 };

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

// What was typed as a number, or nothing if it isn't one.
std::string digits_of(const std::string& typed) {
  std::string digits;
  std::ranges::copy_if(typed, std::back_inserter(digits), [](char c) {
    return c != ' ';
  });
  const bool is_one = digits.size() == kNumberDigits && std::ranges::all_of(digits, [](char c) {
                        return c >= '0' && c <= '9';
                      });
  return is_one ? digits : "";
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

std::string hash_of(const SecretBytes& value) {
  auto text = std::string(kLabel) + std::string(view(value.data(), SecretBytes::size()));
  auto out = hash(text);
  erase(text);
  return out;
}

bool only(std::string_view text, std::string_view also) {
  return std::ranges::all_of(text, [&](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           also.find(c) != std::string_view::npos;
  });
}

// A name, or an IPv4 address written the usual way: 2130706433, 0x7f.1 and 127.1 are addresses too,
// but nobody would recognise them.
bool is_plain_host(std::string_view host) {
  if (!only(host, "._-") || host.ends_with('.')) return false;
  const auto dot = host.rfind('.');
  const auto last = dot == std::string_view::npos ? host : host.substr(dot + 1);
  const bool number = std::ranges::all_of(last, [](char c) {
    return c >= '0' && c <= '9';
  });
  if (!number && !last.starts_with("0x") && !last.starts_with("0X")) return true;
  int parts = 0;
  for (std::size_t start = 0; start <= host.size(); ++parts) {
    const auto end = std::min(host.find('.', start), host.size());
    const auto part = host.substr(start, end - start);
    int value = 0;
    const auto [read, error] = std::from_chars(part.data(), part.data() + part.size(), value);
    if (error != std::errc() || read != part.data() + part.size() || value > 255 ||
        (part.size() > 1 && part[0] == '0'))
      return false;
    start = end + 1;
  }
  return parts == 4;
}

bool is_port(std::string_view port) {
  int value = 0;
  const auto [read, error] = std::from_chars(port.data(), port.data() + port.size(), value);
  return error == std::errc() && read == port.data() + port.size() && port[0] != '0' && value > 0 &&
         value <= 65535;
}

// The server an address reaches, with any port. Nothing for one of the device's own folders, or for
// an address that programs or people could take for another server's: a code can come from anybody.
// Nor for http, as anybody on the way could read the person's password.
std::optional<std::string> server_of(const std::string& address) {
  if (address.size() > 1024 || !std::ranges::all_of(address, [](unsigned char c) {
        return c > ' ' && c < 0x7F;
      }))
    return std::nullopt;
  const bool web = address.starts_with("https://");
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
    // Only for an IPv6 address.
    if (host.find(':') == std::string_view::npos || !only(host, web ? ":." : ":.%"))
      return std::nullopt;
  } else {
    if (const auto colon = server.find(':'); colon != std::string_view::npos) {
      host = server.substr(0, colon);
      port = server.substr(colon);
    }
    if (!is_plain_host(host)) return std::nullopt;
  }
  if (host.empty() || host.starts_with('-')) return std::nullopt;
  if (!port.empty() && (port[0] != ':' || !is_port(port.substr(1)))) return std::nullopt;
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

constexpr std::size_t kHomeCodeDigits = 12;

bool is_home_code(const std::string& text) {
  return text.size() == kHomeCodeDigits &&
         text.find_first_not_of("0123456789abcdef") == std::string::npos;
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

// The six digits that both sides work out by themselves.
std::string number_from(
    const SecretBytes& new_devices_value,
    const SecretBytes& value,
    const PublicKey& new_device,
    const PublicKey& device_with_home,
    const std::string& code_hash
) {
  constexpr std::string_view what = "number";
  std::array<unsigned char, crypto_generichash_BYTES> hashed{};
  crypto_generichash_state state;
  crypto_generichash_init(&state, nullptr, 0, hashed.size());
  crypto_generichash_update(&state, bytes(kLabel), kLabel.size());
  crypto_generichash_update(&state, bytes(what), what.size());
  crypto_generichash_update(&state, new_devices_value.data(), SecretBytes::size());
  crypto_generichash_update(&state, value.data(), SecretBytes::size());
  crypto_generichash_update(&state, new_device.data(), new_device.size());
  crypto_generichash_update(&state, device_with_home.data(), device_with_home.size());
  crypto_generichash_update(&state, bytes(code_hash), code_hash.size());
  crypto_generichash_final(&state, hashed.data(), hashed.size());
  sodium_memzero(&state, sizeof state);
  // Eight bytes make every number as likely as the others, near enough.
  std::uint64_t large = 0;
  for (std::size_t i = 0; i < sizeof large; ++i)
    large = (large << 8U) | hashed[i];
  sodium_memzero(hashed.data(), hashed.size());
  auto number = std::to_string(large % 1'000'000);
  number.insert(0, kNumberDigits - number.size(), '0');
  return number;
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

std::string lock_value(
    Message message,
    const SecretBytes& shared,
    const SecretBytes& value,
    const std::string& before
) {
  return lock(message, shared, view(value.data(), SecretBytes::size()), kValueText, before);
}

std::optional<SecretBytes> unlock_value(
    Message message,
    const SecretBytes& shared,
    std::string_view locked,
    const std::string& before
) {
  auto text = unlock(message, shared, locked, kValueText, before);
  if (!text || text->size() != SecretBytes::size()) return std::nullopt;
  SecretBytes value;
  std::copy_n(bytes(*text), SecretBytes::size(), value.fill());
  erase(*text);
  return value;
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

HomeToCompare to_compare(const HomeToJoin& home) {
  HomeToCompare out{home.address, require_server(home), {}, {}, {}};
  if (const auto repository = holder::git::github_repository(home.address))
    out.account = repository->substr(0, repository->find('/'));
  if (!home.computer.empty()) out.computer = home.computer;
  if (const auto& code = home.home_code; !code.empty())
    out.home_code = code.substr(0, 4) + " " + code.substr(4, 4) + " " + code.substr(8);
  return out;
}

DeviceInvitation::DeviceInvitation(HomeToJoin home, long long now)
    : made_at_(now),
      latest_(now) {
  require_sodium();
  home.address = holder::git::remote_for_sharing(home.address).value_or("");
  require_server(home);
  home.computer = plain_name(home.computer);
  if (!is_home_code(home.home_code)) home.home_code.clear();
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
  if (!home.computer.empty()) code["computer"] = home.computer;
  if (!home.home_code.empty()) code["home_code"] = home.home_code;
  code_ = code.dump();
  code_hash_ = hash(code_);
  erase(code["secret"].get_ref<std::string&>());
  home_ = std::move(home);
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
  auto shared = combine(to_them, from_them, theirs, code_hash_, secret_);
  const auto asked = unlock(
      Message::Request,
      shared,
      std::string_view(message).substr(theirs.size()),
      kRequestText,
      ""
  );
  if (!asked || asked->size() < crypto_generichash_BYTES) return Request::NotValid;
  // Somebody else has the code too, and there's no telling which of them is the person's.
  if (!request_.empty()) {
    end(Reason::TwoDevices);
    return Request::Ended;
  }
  shared_ = std::move(shared);
  their_public_key_ = theirs;
  request_ = message;
  value_hash_ = asked->substr(0, crypto_generichash_BYTES);
  device_name_ = plain_name(asked->substr(crypto_generichash_BYTES));
  // Only now that the other value is settled.
  randombytes_buf(value_.fill(), SecretBytes::size());
  answer_ = lock_value(Message::Answer, shared_, value_, request_);
  answer = answer_;
  return Request::Answered;
}

DeviceInvitation::Request DeviceInvitation::receive_value(
    const std::string& message,
    long long now
) {
  if (ended(now)) return Request::Ended;
  if (request_.empty()) return Request::NotValid;
  if (!value_message_.empty() && message == value_message_) return Request::Answered;
  const auto theirs = unlock_value(Message::Value, shared_, message, request_ + answer_);
  if (!theirs) return Request::NotValid;
  // Whoever asked says two things, or not what they had settled on.
  if (!value_message_.empty() || hash_of(*theirs) != value_hash_) {
    end(Reason::TwoDevices);
    return Request::Ended;
  }
  value_message_ = message;
  number_ = number_from(*theirs, value_, their_public_key_, public_key_, code_hash_);
  value_.erase();
  return Request::Answered;
}

bool DeviceInvitation::is_number(const std::string& typed) const {
  const auto digits = digits_of(typed);
  // Before the other device's value there's no number, so nothing typed can be right.
  return digits.size() == kNumberDigits && !number_.empty() &&
         sodium_memcmp(digits.data(), number_.data(), kNumberDigits) == 0;
}

DeviceInvitation::Typed DeviceInvitation::confirm(
    const std::string& typed,
    const std::string& opens_home,
    std::string& message,
    long long now
) {
  message.clear();
  if (ended(now)) return Typed::Ended;
  if (digits_of(typed).empty()) return Typed::NotANumber;
  if (!is_number(typed)) {
    if (++tries_ < kNumberTries) return Typed::Wrong;
    end(Reason::WrongNumbers);
    return Typed::Ended;
  }
  message =
      lock(Message::Home, shared_, opens_home, kHomeText, request_ + answer_ + value_message_);
  end(Reason::Sent);
  return Typed::Right;
}

void DeviceInvitation::end(Reason reason) {
  if (!ended_) reason_ = reason;
  ended_ = true;
  private_key_.erase();
  secret_.erase();
  shared_.erase();
  value_.erase();
  erase(number_);
  erase(code_);
}

bool DeviceInvitation::ended(long long now) {
  // A clock that was put back would make the code last longer.
  if (now < latest_) end(Reason::ClockChanged);
  if (now - made_at_ >= kCodeLastsSeconds) end(Reason::TooLate);
  latest_ = now;
  return ended_;
}

bool DeviceJoining::is_for(const std::string& code) const { return hash(code) == code_hash_; }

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
    home_.computer = plain_name(parsed.value("computer", ""));
    home_.home_code = parsed.value("home_code", "");
  } catch (const json::exception&) {
    throw std::invalid_argument("not a whole code");
  }
  if (!is_home_code(home_.home_code)) home_.home_code.clear();
  server_ = require_server(home_);
  code_hash_ = hash(code);
}

const std::string& DeviceJoining::request(const std::string& device_name) {
  if (!request_.empty()) return request_;
  SecretBytes private_key;
  crypto_kx_keypair(public_key_.data(), private_key.fill());
  SecretBytes from_them;
  SecretBytes to_them;
  if (crypto_kx_client_session_keys(
          from_them.fill(),
          to_them.fill(),
          public_key_.data(),
          private_key.data(),
          their_public_key_.data()
      ) != 0)
    throw std::invalid_argument("not a whole code");
  shared_ = combine(from_them, to_them, public_key_, code_hash_, secret_);
  secret_.erase();
  randombytes_buf(value_.fill(), SecretBytes::size());
  request_ = std::string(view(public_key_.data(), public_key_.size())) +
             lock(
                 Message::Request,
                 shared_,
                 hash_of(value_) + holder::text::utf8_prefix(device_name, kLongestName),
                 kRequestText,
                 ""
             );
  return request_;
}

std::optional<std::string> DeviceJoining::receive_answer(const std::string& message) {
  if (ended_ || request_.empty()) return std::nullopt;
  if (!answer_.empty() && message == answer_) return value_message_;
  const auto theirs = unlock_value(Message::Answer, shared_, message, request_);
  if (!theirs) return std::nullopt;
  if (!answer_.empty()) {
    ended_ = true;
    shared_.erase();
    erase(number_);
    return std::nullopt;
  }
  answer_ = message;
  value_message_ = lock_value(Message::Value, shared_, value_, request_ + answer_);
  number_ = number_from(value_, *theirs, public_key_, their_public_key_, code_hash_);
  value_.erase();
  return value_message_;
}

std::optional<std::string> DeviceJoining::receive_home(const std::string& message) {
  if (ended_ || answer_.empty()) return std::nullopt;
  auto opens_home =
      unlock(Message::Home, shared_, message, kHomeText, request_ + answer_ + value_message_);
  if (opens_home) {
    ended_ = true;
    shared_.erase();
  }
  return opens_home;
}

} // namespace holder::home
