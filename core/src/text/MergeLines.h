#pragma once

#include <optional>
#include <string>

namespace holder::text {

/// Merges two edits of one text line by line, as git merges a file: the changes each side made to
/// its own lines are both kept. Edits to the same lines, or to lines next to each other, cannot be
/// combined safely, so the result is empty. Line endings are kept as they are.
std::optional<std::string> merge_lines(
    const std::string& base,
    const std::string& mine,
    const std::string& theirs
);

} // namespace holder::text
