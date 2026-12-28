#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace holder::text {

/// What core's own segmenter reports itself as.
inline constexpr std::string_view kFallbackSegmenter = "utf8proc";

struct TextSpan {
  std::size_t start = 0; ///< Byte offset of the span's first byte.
  std::size_t end = 0; ///< Byte offset just past the span's last byte.
};

struct TextSegments {
  std::vector<TextSpan> tokens; ///< Every run that isn't whitespace.
  std::vector<TextSpan> sentences;
};

/// Tokens and sentences of valid UTF-8 [text] from Unicode character properties alone, a
/// simplified Unicode text segmentation (UAX #29). Words join across apostrophes and stops as in
/// "can't" and "3.5"; anything else that isn't whitespace is a token of one grapheme cluster, so
/// "!?" is two and 👨‍👩‍👧 is one. Right for languages written with spaces; a run of
/// Chinese, Japanese or Thai comes back as one word, which needs a dictionary to divide.
TextSegments fallback_segments(std::string_view text);

/// Remove only the leading and trailing Unicode whitespace of valid UTF-8 text.
std::string_view trim_whitespace(std::string_view text);

/// [tokens] of [text] with each keycap within a token, such as 1️⃣, a token of its own, and each
/// punctuation mark beside it too, as "." in "12.3️⃣". Word segmentation looks past a keycap's
/// marks, so ICU and core's own segmenter both give "1️⃣2️⃣" and "Running1️⃣RUNS" as one token.
/// Tokens are never joined: a keycap a host divides stays divided.
std::vector<TextSpan> split_keycaps(std::string_view text, const std::vector<TextSpan>& tokens);

enum class TokenKind { Word, Number, Punctuation, Symbol, Emoji };

/// What a token is, from its characters: a word has a letter; a number has a digit and no letter;
/// an emoji is a pictograph shown as one: by default, as 😀, unless U+FE0E asks for text, or with a
/// variation selector, a zero-width joiner or a skin tone; or a keycap such as 1️⃣, or a flag;
/// punctuation has a punctuation mark; anything else is a symbol, including a pictograph shown as
/// text by default, such as © or ❤ without a variation selector.
TokenKind token_kind(std::string_view token);

/// Whether [text] is valid UTF-8 without NUL characters.
bool valid_text(std::string_view text);

/// How many of [text]'s code points are Unicode letters (categories L*), without normalising it.
/// Combining marks, other characters and invalid bytes count as none, so é counts one either way;
/// but decomposed Hangul is letters too, so "한글" counts two composed and six decomposed.
std::size_t letter_count(std::string_view text);

} // namespace holder::text
