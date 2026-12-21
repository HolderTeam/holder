"""Core's emoji presentation table, generated from the contract's Unicode data (data/unicode)."""

from __future__ import annotations

from generators.clang_format import clang_format
from generators.common import header_lines
from generators.unicode_data import emoji_presentation, ranges

PATH = "core/src/text/EmojiData.cpp"


def generate_emoji() -> str:
    table = ranges(emoji_presentation())
    lines = header_lines(["data/unicode"], "Unicode's Emoji_Presentation property (emoji-data.txt): the "
                         "code points that show as emoji by default. See contract/data/unicode/LICENSE.", "cpp")
    lines += ['#include "text/Emoji.h"', "", "#include <array>", "", "namespace holder::text {", "namespace {", "",
              f"constexpr std::array<CodeRange, {len(table)}> kEmojiPresentation{{{{"]
    lines += [f"    {{0x{first:X}, 0x{last:X}}}," for first, last in table]
    lines += ["}};", "", "} // namespace", "",
              "std::span<const CodeRange> emoji_presentation_ranges() { return kEmojiPresentation; }", "",
              "} // namespace holder::text", ""]
    return clang_format("\n".join(lines), PATH)
