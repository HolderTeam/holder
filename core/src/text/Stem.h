#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::text {

/// A language tag's primary subtag, lower-cased, which Snowball knows as an ISO 639 code; empty
/// when it isn't two or three letters, so a tag can't name a Snowball algorithm such as "porter".
std::string primary_subtag(std::string_view language);

/// [words], lower-case UTF-8, reduced to their stems by Snowball's stemmer for [language]'s
/// primary subtag ("en-GB" is English); nullopt when Snowball has no stemmer for it.
std::optional<std::vector<std::string>> snowball_stems(
    std::string_view language,
    const std::vector<std::string>& words
);

} // namespace holder::text
