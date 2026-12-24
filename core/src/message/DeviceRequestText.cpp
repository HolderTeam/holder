#include "message/DeviceRequestText.h"

#include "message/SshPublicKey.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <set>
#include <string_view>
#include <vector>

namespace holder::message {
namespace {

constexpr std::string_view kHeader = "Holder device key request";
constexpr std::string_view kRepositoryField = "Repository";
constexpr std::string_view kTitleStart = "Holder — ";
constexpr std::string_view kTitleSeparator = " — ";
// The longest device name a key's title holds, in characters.
constexpr std::size_t kMaxTitleDeviceName = 60;
// Lines a wrapped key may continue onto; a key is at most a few hundred characters.
constexpr std::size_t kMaxKeyLines = 12;

constexpr std::string_view kSpace = " \t\r\v\f";
// Lines may be quoted ("> ") by a mail client that forwards the request.
constexpr std::string_view kQuote = " \t\r\v\f>";
constexpr std::string_view kDigits = "0123456789";
constexpr std::string_view kAlphanumeric =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

bool is_alphanumeric(char c) { return kAlphanumeric.find(c) != std::string_view::npos; }

bool is_base64(char c) { return is_alphanumeric(c) || c == '+' || c == '/' || c == '='; }

std::string_view without_leading(std::string_view text, std::string_view characters) {
  text.remove_prefix(std::min(text.find_first_not_of(characters), text.size()));
  return text;
}

std::string_view without_trailing(std::string_view text, std::string_view characters) {
  const auto last = text.find_last_not_of(characters);
  return text.substr(0, last == std::string_view::npos ? 0 : last + 1);
}

std::vector<std::string_view> lines_of(std::string_view text, std::size_t limit) {
  std::vector<std::string_view> lines;
  while (lines.size() < limit) {
    const auto end = text.find('\n');
    lines.push_back(text.substr(0, end));
    if (end == std::string_view::npos) break;
    text.remove_prefix(end + 1);
  }
  return lines;
}

// The key of [type] whose Base64 starts [text], joined across line breaks, or nothing when it
// isn't complete. The shortest complete join wins, so a following line that happens to be Base64
// ("Add this key...") isn't swallowed.
std::optional<std::string> key_at(std::string_view type, std::string_view text) {
  std::string data;
  bool first = true;
  for (auto line : lines_of(text, kMaxKeyLines)) {
    if (!first) line = without_leading(line, kQuote);
    first = false;
    const auto end = std::ranges::find_if_not(line, is_base64);
    const auto run = line.substr(0, static_cast<std::size_t>(end - line.begin()));
    if (run.empty()) return std::nullopt;
    data += run;
    if (is_complete_ssh_key(type, data)) return std::string(type) + " " + data;
    // Text after the run on the same line ends the key: it can't continue further.
    if (run.size() < without_trailing(line, kSpace).size()) return std::nullopt;
  }
  return std::nullopt;
}

// What follows a key's type: its Base64, which a mail client may have wrapped onto the next line.
std::string_view after_type(std::string_view text) {
  text = without_leading(text, kSpace);
  if (!text.starts_with('\n')) return text;
  return without_leading(text.substr(1), kQuote);
}

struct Keys {
  std::set<std::string> complete;
  bool any_incomplete = false;
};

Keys keys_in(std::string_view text) {
  Keys keys;
  for (const auto type : kSshKeyTypes) {
    for (auto at = text.find(type); at != std::string_view::npos; at = text.find(type, at + 1)) {
      const auto after = text.substr(at + type.size());
      const auto data = after_type(after);
      // Every key's Base64 starts with AAAA, the high bytes of its type name's length; without
      // that, the text only names a key type.
      if (data.size() == after.size() || !data.starts_with("AAAA")) continue;
      if (auto key = key_at(type, data)) {
        keys.complete.insert(std::move(*key));
      } else {
        keys.any_incomplete = true;
      }
    }
  }
  return keys;
}

// Every different value [text] gives for the field [name].
std::set<std::string> field_values(std::string_view text, std::string_view name) {
  std::set<std::string> values;
  const auto lines = lines_of(text, std::string_view::npos);
  for (std::size_t at = 0; at < lines.size(); ++at) {
    auto field = without_leading(lines[at], kQuote);
    if (!field.starts_with(name)) continue;
    field.remove_prefix(name.size());
    if (!field.starts_with(':')) continue;
    field = without_trailing(without_leading(field.substr(1), kSpace), kSpace);
    if (field.empty() && name == kRepositoryField && at + 1 < lines.size()) {
      // A mail client moves a long name onto the next line whole.
      const auto next = without_trailing(without_leading(lines[at + 1], kQuote), kSpace);
      if (is_repository(std::string(next))) field = next;
    }
    if (!field.empty()) values.emplace(field);
  }
  return values;
}

std::optional<std::string> only(const std::set<std::string>& values) {
  return values.empty() ? std::nullopt : std::optional(*values.begin());
}

std::string first_characters(const std::string& text, std::size_t limit) {
  std::size_t characters = 0;
  for (std::size_t at = 0; at < text.size(); ++at) {
    const bool starts_character = (static_cast<unsigned char>(text[at]) & 0xc0) != 0x80;
    if (starts_character && characters++ == limit) return text.substr(0, at);
  }
  return text;
}

} // namespace

std::string device_request_text(const DeviceRequest& request) {
  std::string text = std::string(kHeader) + "\n";
  if (request.repository) text += "Repository: " + *request.repository + "\n";
  if (request.device_name) text += "Device: " + *request.device_name + "\n";
  text += "Key: " + request.public_key + "\n";
  return text + "Add this key to the repository as a deploy key with write access.";
}

DeviceRequestTextReading read_device_request(const std::string& text) {
  using enum DeviceRequestTextStatus;
  // Every key in the text must be the same complete key: then the details, wherever they are, can
  // only belong to it.
  const auto keys = keys_in(text);
  if (keys.complete.empty()) return {NoKey, {}};
  if (keys.any_incomplete) return {Incomplete, {}};
  const auto names = field_values(text, "Device");
  const auto repositories = field_values(text, kRepositoryField);
  if (keys.complete.size() > 1 || names.size() > 1 || repositories.size() > 1)
    return {Ambiguous, {}};
  try {
    return {Found, checked({*keys.complete.begin(), only(names), only(repositories)})};
  } catch (const MessageInvalid&) {
    return {InvalidDetails, {}};
  }
}

bool is_login(const std::string& login) {
  return !login.empty() && std::ranges::all_of(login, [](char c) {
    // Managed accounts' logins have an underscore.
    return is_alphanumeric(c) || c == '-' || c == '_';
  });
}

std::string device_key_title(
    const std::string& repository,
    const std::optional<std::string>& device_name,
    const std::optional<KeyAccount>& account
) {
  auto title = std::string(kTitleStart) + repository.substr(repository.find('/') + 1);
  if (device_name) {
    // The name comes from the request, so it loses any '#': only the end may name an account.
    auto name = *device_name;
    std::erase(name, '#');
    title += std::string(kTitleSeparator) + first_characters(name, kMaxTitleDeviceName);
  }
  if (account) title += " (" + account->login + ", #" + std::to_string(account->id) + ")";
  return title;
}

std::optional<KeyTitle> read_device_key_title(const std::string& title) {
  const std::string_view all = title;
  if (!all.starts_with(kTitleStart) || !all.ends_with(')')) return std::nullopt;
  const auto rest = all.substr(kTitleStart.size());
  const auto open = rest.rfind('(');
  if (open == std::string_view::npos) return std::nullopt;
  const auto end = rest.substr(open + 1, rest.size() - open - 2);
  constexpr std::string_view kBeforeId = ", #";
  const auto comma = end.find(kBeforeId);
  if (comma == std::string_view::npos) return std::nullopt;

  KeyTitle read;
  read.account.login = end.substr(0, comma);
  const auto id = end.substr(comma + kBeforeId.size());
  if (!is_login(read.account.login) || id.empty() ||
      id.find_first_not_of(kDigits) != std::string_view::npos)
    return std::nullopt;
  const auto parsed = std::from_chars(id.data(), id.data() + id.size(), read.account.id);
  if (parsed.ec != std::errc{} || read.account.id < 1) return std::nullopt;

  // What's between the repository, which can't hold a separator, and the account.
  const auto base = without_trailing(rest.substr(0, open), " ");
  const auto at = base.find(kTitleSeparator);
  if (without_leading(base.substr(0, at), " ").empty()) return std::nullopt;
  if (at != std::string_view::npos) {
    const auto name = base.substr(at + kTitleSeparator.size());
    if (!without_leading(name, " ").empty()) read.device_name = name;
  }
  return read;
}

} // namespace holder::message
