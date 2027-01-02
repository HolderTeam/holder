#pragma once

#include "card/CardFrontMatter.h"

#include <functional>
#include <string>

namespace holder::home {

// Whether the Home that a card was restored into has this card, resource or person. A backup can
// have been cut short, and then a card lost its links to what wasn't in it.
using IsThere = std::function<bool(const std::string& type, const std::string& id)>;

// [then], an older version of the same card, changed to say what [restored] does. What a backup
// doesn't have stays as it is: fields from a newer Holder, and links or a parent that it left out.
// Without any change it is [then], to the letter.
holder::core::ParsedCardFile laid_over(
    const holder::core::ParsedCardFile& restored,
    const holder::core::ParsedCardFile& then,
    const IsThere& is_there
);
// Whether that changes nothing.
bool says_the_same(
    const holder::core::ParsedCardFile& restored,
    const holder::core::ParsedCardFile& then,
    const IsThere& is_there
);

} // namespace holder::home
