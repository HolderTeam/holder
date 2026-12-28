#pragma once

#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <string>
#include <vector>

namespace holder::sync {

// One part of a record that two devices changed in ways that can't both be kept.
struct RecordClash {
  std::string field; // Where it is, such as "name" or "resource.metadata.creator"; empty for all.
  bool kept_local = false; // Whether this device's side was kept, rather than the other's.
  std::optional<std::string> dropped; // The text that wasn't kept, when it is short text.
};

// Combines two versions of one JSON record that both changed since their common version. base is
// null when there is none. This applies to the field-by-field merges in ProjectFileMerge:
// - A field only one side changed takes that side's value, and objects are combined field by field.
// - "assets" and "placements" are combined item by item, by their IDs. An item's own fields
//   describe one file, so they are taken together.
// - Any other list is one value, and so is a storage location's "configuration": half of one
//   device's and half of the other's would point somewhere neither chose.
// - "updated_at" becomes the later of the two.
// - A field or item one side removed and the other edited is kept, edited.
// - Anything else both sides changed differently is a clash: the remote value is kept, and the
//   clash is added to clashes.
// Fields this version of Holder doesn't know are combined like any others, never dropped.
nlohmann::json merge_records(
    const nlohmann::json* base,
    const nlohmann::json& local,
    const nlohmann::json& remote,
    std::vector<RecordClash>& clashes
);

} // namespace holder::sync
