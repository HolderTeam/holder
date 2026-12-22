#pragma once

#include <cstdint>
#include <span>

namespace holder::text {

/// An inclusive range of code points.
struct CodeRange {
  std::uint32_t first;
  std::uint32_t last;
};

/// The code points that show as emoji by default, without a variation selector (Unicode's
/// Emoji_Presentation), sorted. Generated from the contract's Unicode data (EmojiData.cpp).
std::span<const CodeRange> emoji_presentation_ranges();

/// Whether [code] shows as emoji by default.
bool emoji_presentation(std::uint32_t code);

} // namespace holder::text
