#include "card/LinkVisibility.h"

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadRepo.h"
#include "card/CardRepo.h"

namespace holder::card {

bool link_target_visible(holder::platform::Db& db, const holder::model::CardLink& link) {
  if (link.to_type == "card") {
    if (link.target_project_id.has_value() && *link.target_project_id != link.project_id)
      return true;
    const auto target = CardRepo(db).get(link.to_card_id);
    return target.has_value() && !target->deleted_at.has_value();
  }
  if (link.to_type == "ai_message") {
    const auto target = holder::ai::AiMessageRepo(db, nullptr).get(link.to_card_id);
    return target.has_value() && !target->deleted_at.has_value();
  }
  return true;
}

std::optional<BacklinkSource> resolve_backlink_source(
    holder::platform::Db& db,
    const holder::model::CardLink& link,
    BacklinkSourceScope scope
) {
  const bool require_project = scope == BacklinkSourceScope::LinkProject;
  if (const auto card = CardRepo(db).get(link.from_card_id);
      card && (!require_project || card->project_id == link.project_id)) {
    return BacklinkSource{BacklinkSource::Type::Card, card->deleted_at.has_value()};
  }
  const auto message = holder::ai::AiMessageRepo(db, nullptr).get(link.from_card_id);
  if (!message) return std::nullopt;
  if (require_project) {
    const auto thread = holder::ai::AiThreadRepo(db).get(message->thread_id);
    if (!thread || thread->project_id != link.project_id) return std::nullopt;
  }
  return BacklinkSource{BacklinkSource::Type::AiMessage, message->deleted_at.has_value()};
}

bool backlink_source_visible(holder::platform::Db& db, const holder::model::CardLink& link) {
  const auto source = resolve_backlink_source(db, link, BacklinkSourceScope::AnyProject);
  return source && !source->deleted;
}

} // namespace holder::card
