#include "text/YamlText.h"

#include <utf8proc.h>

#include <cstdio>

namespace holder::text {
namespace {

bool is_noncharacter(utf8proc_int32_t code) {
  return (code & 0xFFFE) == 0xFFFE || (code >= 0xFDD0 && code <= 0xFDEF);
}

// What yaml-cpp writes between the quotes for [text].
std::string quoted_content(const std::string& text) {
  YAML::Emitter out;
  out << YAML::DoubleQuoted << text;
  const std::string quoted = out.c_str();
  return quoted.substr(1, quoted.size() - 2);
}

} // namespace

void write_yaml_text(YAML::Emitter& out, const std::string& text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::string escaped;
  std::size_t written = 0;
  for (std::size_t at = 0; at < text.size();) {
    utf8proc_int32_t code = 0;
    const auto length =
        utf8proc_iterate(bytes + at, static_cast<utf8proc_ssize_t>(text.size() - at), &code);
    if (length > 0 && is_noncharacter(code)) {
      char escape[11];
      std::snprintf(escape, sizeof(escape), "\\U%08X", static_cast<unsigned>(code));
      escaped += quoted_content(text.substr(written, at - written)) + escape;
      written = at + static_cast<std::size_t>(length);
    }
    at += length > 0 ? static_cast<std::size_t>(length) : 1;
  }
  if (written == 0) {
    out << text;
    return;
  }
  // Despite its name, this writes the characters it is given as they are.
  out.WriteIntegralType('"' + escaped + quoted_content(text.substr(written)) + '"');
}

} // namespace holder::text
