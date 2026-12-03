#pragma once

#include <cstddef>

namespace holder::api::support {

inline constexpr std::size_t default_request_body_limit = 1024 * 1024;
inline constexpr std::size_t translation_save_body_limit = 16 * 1024 * 1024;

} // namespace holder::api::support
