#pragma once

#include "model/Card.h"
#include "model/CardLink.h"
#include "model/Milestone.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::core {

// A field at the top of a card's file that this version of Holder doesn't know: written by a newer
// version, or by hand.
struct OtherCardField {
  std::string name;
  std::string text; // Its lines as they are in the file, each with its line break.
  bool operator==(const OtherCardField&) const = default;
};

struct ParsedCardFile {
  holder::model::Card card;
  std::vector<holder::model::CardLink> links;
  std::vector<holder::model::Milestone> milestones;
  // The tags Holder keeps with the card, normalized and each listed once, in the order added.
  // Tags written in the body are not listed here; card_tags (TagExtractor.h) combines the two.
  std::vector<std::string> tags;
  std::string body;
  // Kept whenever the card is written again. A field is left out if its lines don't make sense
  // alone, as when it refers to an anchor in another field.
  std::vector<OtherCardField> other_fields;
  // An AI card's prompt and how its run went, kept as one field, "prompted". The lines it was read
  // from are in other_fields too, and are written again unless this has changed.
  std::optional<holder::contract::CardPrompt> prompted = std::nullopt;
  bool has_front_matter = false;
  // The file opens with front matter that can't be read, so the body holds it. Not set for a
  // Markdown divider: "---" and then a blank line, with no line giving the card's ID before the
  // next "---".
  bool unreadable_front_matter = false;
  bool has_created_at = false;
  bool has_updated_at = false;
};

// An annotation on ordinary text, independent of card type, account and permissions.
// Older clients preserve it with the other extension fields.
enum class AiCredit { None, Written, Edited };
AiCredit ai_credit(const ParsedCardFile& file);
inline bool written_by_ai(const ParsedCardFile& file) {
  return ai_credit(file) == AiCredit::Written;
}
std::vector<OtherCardField> ai_text_fields(
    const std::string& title,
    const std::string& body,
    bool credit
);
void set_ai_credit(ParsedCardFile& file, AiCredit credit);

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
    const std::vector<std::string>& tags,
    const std::vector<OtherCardField>& other_fields = {},
    const std::optional<holder::contract::CardPrompt>& prompted = std::nullopt
);
// The whole file: use this to write a card that was read from its file, so nothing in it is lost.
std::string render_card_file(const ParsedCardFile& file);
bool same_prompt(
    const std::optional<holder::contract::CardPrompt>& a,
    const std::optional<holder::contract::CardPrompt>& b
);

} // namespace holder::core
