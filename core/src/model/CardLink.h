#pragma once

#include <optional>
#include <string>

namespace holder::model {

inline constexpr char kConflictCopyLinkKind[] = "conflict_copy_of";

struct CardLink {
  std::string project_id;
  std::string from_card_id;
  std::string to_card_id;
  std::string to_type;
  std::string kind;
  std::optional<std::string> label;
  long long created_at = 0;
  // Null means the target belongs to the source project.
  std::optional<std::string> target_project_id;
};

// Whether a link means nothing once the card it points to is deleted for good. Files can keep such
// links: removing them there would look like an edit to a device that syncs. A conflict copy still
// says which card it was a copy of, and a card in another project can't be checked.
inline bool needs_its_target(const CardLink& link) {
  return link.to_type == "card" && link.kind != kConflictCopyLinkKind &&
         link.target_project_id.value_or(link.project_id) == link.project_id;
}

} // namespace holder::model
