#include "home/RestoredCards.h"

#include <algorithm>
#include <tuple>
#include <vector>

namespace holder::home {
namespace {

using holder::core::ParsedCardFile;
using holder::model::CardLink;
using holder::model::Milestone;

// A backup has no IDs or dates for these.
bool same(const CardLink& a, const CardLink& b) {
  return std::tie(a.to_type, a.to_card_id, a.kind, a.label, a.target_project_id) ==
         std::tie(b.to_type, b.to_card_id, b.kind, b.label, b.target_project_id);
}

bool same(const Milestone& a, const Milestone& b) {
  return std::tie(a.dates, a.kind, a.description, a.people, a.outcome) ==
         std::tie(b.dates, b.kind, b.description, b.people, b.outcome);
}

// [now], with those that [then] has too exactly as they are there, and those of [then] to keep. In
// the order of [then] if they are all the same.
template <class Item, class Keep>
std::vector<Item> combined(const std::vector<Item>& now, std::vector<Item> then, const Keep& keep) {
  const auto before = then;
  std::vector<Item> out;
  bool added = false;
  for (const auto& item : now) {
    const auto found = std::ranges::find_if(then, [&](const auto& other) {
      return same(item, other);
    });
    added = added || found == then.end();
    out.push_back(found == then.end() ? item : *found);
    if (found != then.end()) then.erase(found);
  }
  bool removed = false;
  for (auto& item : then) {
    if (keep(item))
      out.push_back(std::move(item));
    else
      removed = true;
  }
  return added || removed ? out : before;
}

} // namespace

ParsedCardFile laid_over(
    const ParsedCardFile& restored,
    const ParsedCardFile& then,
    const IsThere& is_there
) {
  auto out = then;
  out.card.title = restored.card.title;
  out.card.card_type = restored.card.card_type;
  out.card.sort_key = restored.card.sort_key;
  out.card.deleted_at = restored.card.deleted_at;
  if (restored.card.parent_card_id || !then.card.parent_card_id ||
      is_there("card", *then.card.parent_card_id))
    out.card.parent_card_id = restored.card.parent_card_id;
  out.body = restored.body;
  out.tags = restored.tags;
  out.prompted = restored.prompted;
  out.links = combined(restored.links, then.links, [&](const CardLink& link) {
    return !link.target_project_id && !is_there(link.to_type, link.to_card_id);
  });
  out.milestones = combined(restored.milestones, then.milestones, [](const Milestone&) {
    return false;
  });
  // Made from the text that it is about.
  if (const auto credit = holder::core::ai_credit(restored);
      credit != holder::core::ai_credit(then) || out.body != then.body ||
      out.card.title != then.card.title)
    holder::core::set_ai_credit(out, credit);
  if (holder::core::render_card_file(out) != holder::core::render_card_file(then))
    out.card.updated_at = std::max(restored.card.updated_at, then.card.updated_at);
  return out;
}

bool says_the_same(
    const ParsedCardFile& restored,
    const ParsedCardFile& then,
    const IsThere& is_there
) {
  return holder::core::render_card_file(laid_over(restored, then, is_there)) ==
         holder::core::render_card_file(then);
}

} // namespace holder::home
