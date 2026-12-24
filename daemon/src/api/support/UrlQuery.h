#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace holder::api::support {

inline int hex_digit(char character) {
  if (character >= '0' && character <= '9') return character - '0';
  if (character >= 'a' && character <= 'f') return character - 'a' + 10;
  if (character >= 'A' && character <= 'F') return character - 'A' + 10;
  return -1;
}
inline std::string decode_uri_component(std::string_view input, bool query) {
  std::string result;
  result.reserve(input.size());
  for (std::size_t index = 0; index < input.size(); ++index) {
    if (query && input[index] == '+') {
      result.push_back(' ');
      continue;
    }
    if (input[index] != '%') {
      result.push_back(input[index]);
      continue;
    }
    if (input.size() - index < 3)
      throw std::invalid_argument("invalid percent escape in URL parameter");
    const int high = hex_digit(input[index + 1]);
    const int low = hex_digit(input[index + 2]);
    if (high < 0 || low < 0) throw std::invalid_argument("invalid percent escape in URL parameter");
    result.push_back(static_cast<char>(high * 16 + low));
    index += 2;
  }
  return result;
}
inline std::map<std::string, std::string> decode_query(std::string_view input) {
  std::map<std::string, std::string> values;
  while (!input.empty()) {
    const auto separator = input.find('&');
    const auto entry = input.substr(0, separator);
    const auto equals = entry.find('=');
    auto key = decode_uri_component(entry.substr(0, equals), true);
    auto value = equals == std::string_view::npos
                     ? std::string{}
                     : decode_uri_component(entry.substr(equals + 1), true);
    if (!values.emplace(std::move(key), std::move(value)).second)
      throw std::invalid_argument("duplicate query parameter");
    if (separator == std::string_view::npos) break;
    input.remove_prefix(separator + 1);
  }
  return values;
}
} // namespace holder::api::support
