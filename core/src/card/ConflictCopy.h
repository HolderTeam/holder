#pragma once

#include "card/CardFrontMatter.h"

#include <string>

namespace holder::card {

// What the title of such a copy ends with.
inline constexpr const char* kConflictCopySuffix = " (conflicted copy)";

// A new card holding `version` of a card, for when two versions can't be merged: titled "<title>
// (conflicted copy)" and linked to the card it is a copy of. It keeps the version's text, tags,
// links, milestones, parent and any fields this version of Holder doesn't know. The caller places
// it among its siblings.
holder::core::ParsedCardFile make_conflict_copy(
    const holder::core::ParsedCardFile& version,
    const std::string& project_id,
    const std::string& copy_id,
    long long now
);

} // namespace holder::card
