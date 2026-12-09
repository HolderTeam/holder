#include "api/Contract.h"

#include "capi/Context.h"
#include "card/CardRepo.h"
#include "project/ProjectRepo.h"

#include <optional>
#include <string>
#include <utility>

namespace holder::contract {

namespace {

std::optional<CardSummary> summary(const std::optional<holder::model::Card>& card) {
  if (!card) return std::nullopt;
  return CardSummary{card->card_id, card->title, card->deleted_at};
}

} // namespace

CardNeighbours get_card_neighbours(
    holder_context& context,
    std::string project_id,
    std::string card_id
) {
  if (!holder::project::ProjectRepo(context.db).get(project_id))
    throw NotFound("Project not found.");
  holder::card::CardRepo cards(context.db);
  const auto card = cards.find_by_id(project_id, card_id, holder::model::CardScope::Live);
  if (!card) throw NotFound("Card not found in this project.");
  const auto around = cards.find_neighbours(*card);
  return {
      summary(around.newer),
      summary(around.older),
      summary(around.next_sibling),
      summary(around.previous_sibling),
  };
}

} // namespace holder::contract
