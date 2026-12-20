#pragma once

#include <cstddef>

namespace holder::api::support {

inline constexpr std::size_t default_request_body_limit = 1024 * 1024;
inline constexpr std::size_t translation_save_body_limit = 16 * 1024 * 1024;
// Bounds the text routes' responses, not their requests: decoded JSON text is never longer
// than its body, and each result piece covers bytes of the text. tokenize's index scheme needs a
// separator byte between tokens, so 100,000 bytes give at most 50,000 tokens. segment's words
// don't overlap, nor do its sentences, so there are at most 100,000 of each (a few MB of JSON).
// Only the daemon is limited; core's own callers process any length.
inline constexpr std::size_t text_body_limit = 100'000;

} // namespace holder::api::support
