#pragma once

#include "model/Card.h"
#include "model/CardLink.h"
#include "model/Milestone.h"

#include <string>
#include <string_view>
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
  // Markdown divider: "---" and then a blank line, with no line giving the card's ID before the
  // next "---".
  bool unreadable_front_matter = false;
  bool has_created_at = false;
  bool has_updated_at = false;
};

// Invalid front matter returns the original body with no partially parsed metadata.
// Allocation failure propagates instead of reclassifying valid metadata as body text.
// Give the ID of the card the file is for, when a file that can't be read must not be taken for
// text.
ParsedCardFile parse_card_file(const std::string& raw, std::string_view card_id = {});
// Makes the file's links and milestones the card's own, whatever IDs the file gives, and dates any
// that have no date from the card's creation.
void assign_to_card(ParsedCardFile& parsed, const holder::model::Card& card);
// Reads a card's file to write it again, or to be edited: use this wherever a card file is
// rewritten. A file with no front matter, such as Markdown added with Git, is all body and gets
// some when it is written. Front matter that can't be read, or is another card's, throws
// CardFileError: writing would leave it in the body and lose what it holds. The card's own project
// is used whatever the file says.
ParsedCardFile parse_card_for_change(const std::string& raw, const holder::model::Card& card);
std::string render_card_front_matter(
    const holder::model::Card& card,
    const std::vector<holder::model::CardLink>& links,
    const std::vector<holder::model::Milestone>& milestones,
    const std::vector<std::string>& tags
);

} // namespace holder::core
