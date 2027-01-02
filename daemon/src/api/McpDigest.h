#pragma once

#include <openssl/sha.h>

#include <array>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::api::mcp {

inline std::string sha256_hex(std::string_view text) {
  std::array<unsigned char, SHA256_DIGEST_LENGTH> bytes{};
  if (SHA256(reinterpret_cast<const unsigned char*>(text.data()), text.size(), bytes.data()) ==
      nullptr) {
    throw std::runtime_error("Could not calculate an MCP digest.");
  }
  std::string hex;
  hex.reserve(bytes.size() * 2);
  constexpr auto digits = "0123456789abcdef";
  for (const auto byte : bytes) {
    hex += digits[byte >> 4];
    hex += digits[byte & 15];
  }
  return hex;
}

} // namespace holder::api::mcp
