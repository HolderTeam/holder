#include "text/Unicode.h"

#include <utf8proc.h>

#include <cstdlib>
#include <memory>

namespace holder::text {

std::string caseless_key(std::string_view text) {
  utf8proc_uint8_t* folded = nullptr;
  const utf8proc_ssize_t length = utf8proc_map(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()),
      &folded,
      static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD)
  );
  if (length < 0) return std::string(text); // not valid UTF-8
  const std::unique_ptr<utf8proc_uint8_t, decltype(&std::free)> owned(folded, std::free);
  return {reinterpret_cast<const char*>(folded), static_cast<std::size_t>(length)};
}

bool equal_ignoring_case(std::string_view a, std::string_view b) {
  return caseless_key(a) == caseless_key(b);
}

} // namespace holder::text
