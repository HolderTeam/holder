#pragma once

#include <string>
#include <string_view>

namespace holder::text {

/// [text] with full Unicode case folding and canonical composition (NFC), so strings that differ
/// only in case, or in how their characters are composed, have the same key: "Straße" and
/// "STRASSE", or "é" as one character and as "e" with a combining accent. Nothing else is folded:
/// compatibility forms such as "x²" or full-width letters, and invisible characters such as
/// joiners, stay as they are. Text that isn't valid UTF-8 comes back unchanged, so it matches only
/// itself.
std::string caseless_key(std::string_view text);

/// A secondary key for people search only. The input is already case-folded.
/// Preserve distinctions in the original name for equality, evidence and ranking.
std::string name_search_key(std::string_view folded);

/// Whether [a] and [b] have the same [caseless_key].
bool equal_ignoring_case(std::string_view a, std::string_view b);

/// At most the first [max_bytes] bytes of [text], cut before a UTF-8 continuation byte so a
/// character is never split.
std::string utf8_prefix(std::string_view text, std::size_t max_bytes);

} // namespace holder::text
