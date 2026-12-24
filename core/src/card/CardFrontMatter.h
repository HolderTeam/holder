#pragma once

#include "model/Card.h"
#include "model/CardLink.h"
#include "model/Milestone.h"

#include <string>
#include <vector>

namespace holder::core {

struct ParsedCardFile {
  holder::model::Card card;
  std::vector<holder::model::CardLink> links;
  std::vector<holder::model::Milestone> milestones;
  // The tags Holder keeps with the card, normalized and each listed once, in the order added.
  // Tags written in the body are not listed here; card_tags (TagExtractor.h) combines the two.
  std::vector<std::string> tags;
  std::string body;
  bool has_front_matter = false;
  // The file opens with front matter that can't be read, so the body holds it. Not set for a
  // Markdown divider: "---" and then a blank line, with no card_id just below it.
  bool unreadable_front_matter = false;
  bool has_created_at = false;
  bool has_updated_at = false;
};

// Invalid front matter returns the original body with no partially parsed metadata.
// Allocation failure propagates instead of reclassifying valid metadata as body text.
ParsedCardFile parse_card_file(const std::string& raw);
// Makes the file's links and milestones the card's own, whatever IDs the file gives, and dates any
// that have no date from the card's creation.
void assign_to_card(ParsedCardFile& parsed, const holder::model::Card& card);
std::string render_card_front_matter(
    const holder::model::Card& card,
    const std::vector<holder::model::CardLink>& links,
    const std::vector<holder::model::Milestone>& milestones,
    const std::vector<std::string>& tags
);

} // namespace holder::core
