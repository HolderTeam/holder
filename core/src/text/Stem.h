#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::text {

/// [words], lower-case UTF-8, reduced to their stems by Snowball's stemmer for [language]'s
/// primary subtag ("en-GB" is English); nullopt when Snowball has no stemmer for it.
std::optional<std::vector<std::string>> snowball_stems(
    std::string_view language,
    const std::vector<std::string>& words
);

} // namespace holder::text
