#include "text/HtmlEntities.h"

#include <utf8proc.h>

#include <algorithm>
#include <cstdint>

namespace holder::text {

std::optional<std::string> decode_character_reference(std::string_view reference) {
  if (reference.size() < 3 || reference.front() != '&' || reference.back() != ';')
    return std::nullopt;
  const auto name = reference.substr(1, reference.size() - 2);
  if (name.front() != '#') {
    const auto entities = html_entities();
    const auto found = std::lower_bound(
        entities.begin(),
        entities.end(),
        name,
        [](const HtmlEntity& entity, std::string_view wanted) {
          return entity.name < wanted;
        }
    );
    if (found == entities.end() || found->name != name) return std::nullopt;
    return std::string(found->text);
  }
  // CommonMark's numeric references: up to 7 decimal or 6 hexadecimal digits.
  const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
  const auto digits = name.substr(hex ? 2 : 1);
  if (digits.empty() || digits.size() > (hex ? 6U : 7U)) return std::nullopt;
  std::int32_t code = 0;
  for (const auto c : digits) {
    int value = 0;
    if (c >= '0' && c <= '9') {
      value = c - '0';
    } else if (hex && c >= 'a' && c <= 'f') {
      value = c - 'a' + 10;
    } else if (hex && c >= 'A' && c <= 'F') {
      value = c - 'A' + 10;
    } else {
      return std::nullopt;
    }
    code = code * (hex ? 16 : 10) + value;
  }
  // No character, or a surrogate: the replacement character, as CommonMark says.
  if (code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) code = 0xFFFD;
  utf8proc_uint8_t bytes[4];
  const auto size = utf8proc_encode_char(code, bytes);
  return std::string(reinterpret_cast<const char*>(bytes), static_cast<std::size_t>(size));
}

} // namespace holder::text
