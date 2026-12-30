#include "privacy/Password.h"

#include "privacy/PrivacyError.h"

#include <sodium.h>
#include <utf8proc.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <stdexcept>

namespace holder::privacy {
namespace {

// Unicode's White_Space property.
bool is_white_space(utf8proc_int32_t code) {
  return (code >= 0x09 && code <= 0x0d) || code == 0x20 || code == 0x85 || code == 0xa0 ||
         code == 0x1680 || (code >= 0x2000 && code <= 0x200a) || code == 0x2028 || code == 0x2029 ||
         code == 0x202f || code == 0x205f || code == 0x3000;
}

// Unicode's Default_Ignorable_Code_Point property: what nobody sees, but messengers and web pages
// slip into text that is copied, such as joiners, soft hyphens and marks of its direction.
bool is_invisible(utf8proc_int32_t code) {
  return code == 0xad || code == 0x34f || code == 0x61c || (code >= 0x115f && code <= 0x1160) ||
         (code >= 0x17b4 && code <= 0x17b5) || (code >= 0x180b && code <= 0x180f) ||
         (code >= 0x200b && code <= 0x200f) || (code >= 0x202a && code <= 0x202e) ||
         (code >= 0x2060 && code <= 0x206f) || code == 0x3164 ||
         (code >= 0xfe00 && code <= 0xfe0f) || code == 0xfeff || code == 0xffa0 ||
         (code >= 0xfff0 && code <= 0xfff8) || (code >= 0xe0000 && code <= 0xe0fff);
}

std::string without_spaces(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  while (!text.empty()) {
    utf8proc_int32_t code = 0;
    const auto size = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
        static_cast<utf8proc_ssize_t>(text.size()),
        &code
    );
    if (size <= 0) throw std::invalid_argument("the password isn't valid text");
    if (!is_white_space(code) && !is_invisible(code))
      out.append(text.substr(0, static_cast<std::size_t>(size)));
    text.remove_prefix(static_cast<std::size_t>(size));
  }
  return out;
}

std::string nfkc(const std::string& text) {
  utf8proc_uint8_t* mapped = nullptr;
  const auto size = utf8proc_map(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()),
      &mapped,
      static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_COMPAT)
  );
  const std::unique_ptr<utf8proc_uint8_t, decltype(&std::free)> owned(mapped, std::free);
  if (size < 0) throw std::runtime_error("couldn't normalise the password"); // LCOV_EXCL_LINE
  return std::string(reinterpret_cast<const char*>(mapped), static_cast<std::size_t>(size));
}

} // namespace

std::string normalize_password(std::string_view typed) {
  // Spaces go before composing, as one could keep an accent from its letter, and again after, as
  // composing makes some: a lone "´" becomes a space and an accent.
  auto text = without_spaces(nfkc(without_spaces(typed)));
  std::transform(text.begin(), text.end(), text.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  // What only now stands together, such as an accent that has no capital form.
  text = nfkc(text);
  if (text.empty()) throw std::invalid_argument("the password is empty");
  return text;
}

std::string generate_password() {
  if (sodium_init() < 0)
    throw PrivacyError(PrivacyErrorCode::PrivacyCryptoFailed, "failed to initialize libsodium");
  constexpr int kWordCount = 6;
  const auto words = password_words();
  std::string password;
  for (int i = 0; i < kWordCount; ++i) {
    if (i > 0) password += ' ';
    password += words[randombytes_uniform(static_cast<std::uint32_t>(words.size()))];
  }
  return password;
}

std::size_t password_characters(std::string_view normalized) {
  return static_cast<std::size_t>(std::count_if(
      normalized.begin(),
      normalized.end(),
      [](unsigned char c) {
        return (c & 0xc0) != 0x80;
      }
  ));
}

} // namespace holder::privacy
