#pragma once

#include <cstddef>

namespace holder::api::support {

inline constexpr std::size_t default_request_body_limit = 1024 * 1024;
inline constexpr std::size_t translation_save_body_limit = 16 * 1024 * 1024;
// Bounds POST /text/tokenize's response, not its request: the index scheme needs a separator
// byte between tokens, and decoded JSON text is never longer than its body, so 100,000 bytes
// give at most 50,000 tokens (a few MB of JSON). Only the daemon is limited; core's own callers
// tokenize any length. Revisit when a scheme can put tokens side by side (#844's ICU segmentation).
inline constexpr std::size_t tokenize_body_limit = 100'000;

} // namespace holder::api::support
