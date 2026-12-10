#include "text/Unicode.h"

#include <utf8proc.h>

#include <cstdlib>
#include <memory>
#include <optional>

namespace holder::text {

namespace {

// [text] mapped by utf8proc with [options]; empty when it isn't valid UTF-8.
std::optional<std::string> mapped(std::string_view text, int options) {
  utf8proc_uint8_t* out = nullptr;
  const utf8proc_ssize_t length = utf8proc_map(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()),
      &out,
      static_cast<utf8proc_option_t>(options)
  );
  if (length < 0) return std::nullopt;
  const std::unique_ptr<utf8proc_uint8_t, decltype(&std::free)> owned(out, std::free);
  return std::string(reinterpret_cast<const char*>(out), static_cast<std::size_t>(length));
}

} // namespace

std::string caseless_key(std::string_view text) {
  // Unicode's canonical caseless match folds text already in canonical order (NFD), so that a
  // combining mark that folds to a letter, such as the Greek iota subscript, lands in the same
  // place however the marks arrived. Folding then recomposes (NFC).
  const auto decomposed = mapped(text, UTF8PROC_STABLE | UTF8PROC_DECOMPOSE);
  if (!decomposed) return std::string(text); // not valid UTF-8
  const auto folded = mapped(*decomposed, UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD);
  return folded ? *folded : *decomposed; // LCOV_EXCL_BR_LINE: NFD output is always valid UTF-8
}

bool equal_ignoring_case(std::string_view a, std::string_view b) {
  return caseless_key(a) == caseless_key(b);
}

std::string utf8_prefix(std::string_view text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) return std::string(text);
  std::size_t end = max_bytes;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
    --end;
  return std::string(text.substr(0, end));
}

} // namespace holder::text
