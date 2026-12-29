#include "text/Unicode.h"

#include <utf8proc.h>

#include <algorithm>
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

std::string name_search_key(std::string_view folded) {
  if (std::all_of(folded.begin(), folded.end(), [](unsigned char c) {
        return c < 0x80;
      }))
    return std::string(folded);
  const auto decomposed = mapped(folded, UTF8PROC_STABLE | UTF8PROC_DECOMPOSE);
  if (!decomposed) return std::string(folded);

  // Limit accent removal to combining diacritics attached to basic Latin letters.
  // Stripping all marks would also change vowels in other writing systems.
  std::string result;
  bool latin = false;
  for (std::string_view remaining = *decomposed; !remaining.empty();) {
    utf8proc_int32_t code = 0;
    const auto n = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t*>(remaining.data()),
        static_cast<utf8proc_ssize_t>(remaining.size()),
        &code
    );
    if (n <= 0) return std::string(folded);
    const auto character = remaining.substr(0, static_cast<std::size_t>(n));
    remaining.remove_prefix(character.size());
    if (latin && code >= 0x0300 && code <= 0x036f &&
        utf8proc_get_property(code)->combining_class != 0)
      continue;
    latin = code >= 'a' && code <= 'z';
    if (code == 0x2019)
      result += '\'';
    else
      result += character;
  }
  return mapped(result, UTF8PROC_STABLE | UTF8PROC_COMPOSE).value_or(std::string(folded));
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
