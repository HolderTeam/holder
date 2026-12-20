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
  std::vector<TextSpan> words;
  std::vector<TextSpan> sentences;
};

/// Words and sentences of valid UTF-8 [text] from Unicode character categories alone, a
/// simplified Unicode text segmentation (UAX #29). Right for languages written with spaces; a run
/// of Chinese, Japanese or Thai comes back as one word, which needs a dictionary to divide.
TextSegments fallback_segments(std::string_view text);

/// Whether [text] is valid UTF-8 without NUL characters.
bool valid_text(std::string_view text);

/// How many of [text]'s code points are Unicode letters (categories L*), without normalising it.
/// Combining marks, other characters and invalid bytes count as none, so é counts one either way;
/// but decomposed Hangul is letters too, so "한글" counts two composed and six decomposed.
std::size_t letter_count(std::string_view text);

} // namespace holder::text
