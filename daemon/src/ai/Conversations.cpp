#include "ai/Conversations.h"

#include "ai/TitleText.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "card/CardTypes.h"
#include "git/RepoLocks.h"
#include "identity/Uuid.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace holder::ai {
namespace {

using holder::card::CardRepo;
using holder::card::CardStore;
using holder::model::Card;

holder::model::Project require_project(holder::platform::Db& db, const std::string& project_id) {
  auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project) throw std::invalid_argument("Project not found.");
  return std::move(*project);
}

Card new_card(
    const holder::model::Project& project,
    std::string_view type,
    std::string title,
    std::optional<std::string> parent,
    long long now
) {
  Card card;
  card.card_id = holder::identity::generate_id(project.id_scheme);
  card.project_id = project.project_id;
  card.title = std::move(title);
  card.parent_card_id = std::move(parent);
  card.created_at = card.updated_at = now;
  card.card_type = std::string(type);
  return card;
}

std::optional<Card> live_card(
    holder::platform::Db& db,
    const std::string& card_id,
    std::string_view type
) {
  auto card = CardRepo(db).get(card_id);
  if (!card || card->deleted_at || card->card_type != type) return std::nullopt;
  return card;
}

std::optional<Exchange> read_exchange(const holder::model::Project& project, Card card) {
  auto text = holder::card::read_card_text(project, card);
  if (!text || !text->prompted) return std::nullopt;
  return Exchange{std::move(card), std::move(*text->prompted), std::move(text->content)};
}

} // namespace

std::optional<Card> find_conversation(holder::platform::Db& db, const std::string& thread_id) {
  return live_card(db, thread_id, holder::card::kThreadCardType);
}

std::vector<Card> list_conversations(holder::platform::Db& db, const std::string& project_id) {
  auto cards = CardRepo(db).list_all(project_id);
  std::erase_if(cards, [](const Card& card) {
    return card.deleted_at || card.card_type != holder::card::kThreadCardType;
  });
  std::ranges::sort(cards, [](const Card& a, const Card& b) {
    return std::tie(b.updated_at, b.card_id) < std::tie(a.updated_at, a.card_id);
  });
  return cards;
}

std::string start_conversation(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& project_id,
    const std::optional<std::string>& card_id,
    const std::string& title,
    long long now,
    const std::string& thread_id
) {
  auto card =
      new_card(require_project(db, project_id), holder::card::kThreadCardType, title, card_id, now);
  if (!thread_id.empty()) card.card_id = thread_id;
  CardStore(db, fts).create(card, "");
  return card.card_id;
}

void rename_conversation(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& thread_id,
    const std::string& from,
    const std::string& title,
    long long now
) {
  if (title == from) return;
  const auto found = find_conversation(db, thread_id);
  if (!found) return;
  const auto mutex = holder::git::repo_mutex_for(require_project(db, found->project_id).root_path);
  const std::lock_guard lock(*mutex);
  const auto current = find_conversation(db, thread_id);
  if (!current || current->title != from) return;
  holder::card::CardTextChange change;
  change.title = title;
  change.updated_at = std::max<long long>(now, current->updated_at);
  CardStore(db, fts).save_text(current->project_id, thread_id, change);
}

std::vector<Exchange> list_exchanges(holder::platform::Db& db, const std::string& thread_id) {
  std::vector<Exchange> out;
  const auto thread = find_conversation(db, thread_id);
  if (!thread) return out;
  const auto project = require_project(db, thread->project_id);
  for (auto& card : CardRepo(db).list_children(thread->project_id, thread_id)) {
    if (card.deleted_at || card.card_type != holder::card::kAiCardType) continue;
    if (auto exchange = read_exchange(project, std::move(card)))
      out.push_back(std::move(*exchange));
  }
  return out;
}

std::optional<Exchange> find_exchange(holder::platform::Db& db, const std::string& card_id) {
  auto card = live_card(db, card_id, holder::card::kAiCardType);
  if (!card) return std::nullopt;
  const auto project = require_project(db, card->project_id);
  return read_exchange(project, std::move(*card));
}

Exchange new_exchange(
    holder::platform::Db& db,
    const std::string& thread_id,
    holder::contract::CardPrompt prompted,
    long long now
) {
  const auto thread = find_conversation(db, thread_id);
  if (!thread) throw std::invalid_argument("The conversation is no longer there.");
  auto title = title_text::first_words_title(prompted.prompt, 12);
  if (title.empty()) title = "Prompt";
  return {
      new_card(
          require_project(db, thread->project_id),
          holder::card::kAiCardType,
          std::move(title),
          thread_id,
          now
      ),
      std::move(prompted),
      {}
  };
}

void save_exchange(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const Exchange& exchange
) {
  CardStore(db, fts)
      .create(exchange.card, exchange.reply, std::nullopt, {}, {}, {}, {}, exchange.prompted);
}

bool finish_exchange(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const Exchange& exchange,
    long long now
) {
  holder::card::CardTextChange change;
  change.content = exchange.reply;
  change.prompted = exchange.prompted;
  change.updated_at = now;
  return CardStore(db, fts).save_text(exchange.card.project_id, exchange.card.card_id, change);
}

} // namespace holder::ai
