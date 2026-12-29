#include "card/ConflictCopy.h"

#include "identity/Uuid.h"
#include "model/CardLink.h"

#include <optional>
#include <vector>

namespace holder::card {

holder::core::ParsedCardFile make_conflict_copy(
    const holder::core::ParsedCardFile& version,
    const std::string& project_id,
    const std::string& copy_id,
    long long now
) {
  const auto& original_id = version.card.card_id;
  holder::core::ParsedCardFile copy;
  copy.card.card_id = copy_id;
  copy.card.project_id = project_id;
  copy.card.title = version.card.title + " (conflicted copy)";
  copy.card.parent_card_id = version.card.parent_card_id;
  copy.card.created_at = now;
  copy.card.updated_at = now;
  copy.tags = version.tags;
  copy.body = version.body;
  copy.other_fields = version.other_fields;
  copy.card.card_type = version.card.card_type;
  copy.prompted = version.prompted;

  copy.links = version.links;
  // A copy of a copy points at the card it was made from, not at that card's own original.
  std::erase_if(copy.links, [](const auto& link) {
    return link.kind == holder::model::kConflictCopyLinkKind;
  });
  for (auto& link : copy.links) {
    link.project_id = project_id;
    link.from_card_id = copy_id;
    // The version's links to itself become the copy's links to itself.
    if (link.to_type == "card" && link.to_card_id == original_id &&
        link.target_project_id.value_or(project_id) == project_id)
      link.to_card_id = copy_id;
  }
  copy.links.push_back(
      {project_id,
       copy_id,
       original_id,
       "card",
       holder::model::kConflictCopyLinkKind,
       std::nullopt,
       now,
       std::nullopt}
  );

  copy.milestones = version.milestones;
  for (auto& milestone : copy.milestones) {
    milestone.milestone_id = holder::identity::uuid_v4();
    milestone.project_id = project_id;
    milestone.card_id = copy_id;
  }
  return copy;
}

} // namespace holder::card
