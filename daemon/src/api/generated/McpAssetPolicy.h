// Generated from contract/generators (mcp) by compiler.
// Do not edit; change the contract, then run make -C contract update.
//
// MCP inline attachment limits.
#pragma once
#include <cstddef>
namespace holder::api::mcp {
inline constexpr std::size_t upload_limit = 32768;
inline constexpr std::size_t download_limit = 131072;
inline constexpr std::size_t filename_limit = 128;
} // namespace holder::api::mcp
