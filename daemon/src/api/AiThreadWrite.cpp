#include "api/AiThreadWrite.h"

#include "ai/Conversations.h"
#include "api/AiThreadRead.h"
#include "api/CoreErrors.h"
#include "api/support/Time.h"
#include "card/CardPlacementError.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "project/ProjectRepo.h"
#include "sync/UnreadProject.h"

#include <stdexcept>
#include <utility>

namespace holder::api {
namespace {

holder::model::Card require_thread(holder::platform::Db& db, const std::string& thread_id) {
  auto thread = holder::ai::find_conversation(db, thread_id);
  if (!thread) throw AiThreadNotFound{};
  return std::move(*thread);
}

// Throws invalid_argument when a conversation can't go under the card.
template <typename Change> void place(Change change) {
  try {
    change();
  } catch (const holder::card::CardPlacementError&) {
    throw std::invalid_argument("Card not found.");
  }
}

} // namespace

AiThreadCreateResponse post_ai_threads(
    holder::platform::Db& db,
    const std::function<std::string()>& uuid_v4,
    AiThreadCreateRequest request
) {
  auto thread_id = request.thread_id.value_or(std::nullopt).value_or("");
  if (thread_id.empty()) thread_id = uuid_v4();
  // A rebuild turns down a card with any other ID, and the project with it.
  else if (!holder::identity::is_valid_uuid(thread_id))
    throw std::invalid_argument("thread_id must be a version 4 or 7 UUID.");
  auto created_at = request.created_at.value_or(std::nullopt).value_or(0);
  if (created_at <= 0) created_at = support::now_epoch_seconds();

  const auto project = holder::project::ProjectRepo(db).get(request.project_id);
  if (!project) throw std::invalid_argument("Project not found.");
  holder::index::FtsIndexer fts(db);
  holder::contract::with_contract_errors([&] {
    holder::sync::read_unread_project(db, &fts, *project);
  });
  place([&] {
    holder::ai::start_conversation(
        db,
        &fts,
        request.project_id,
        request.card_id.value_or(std::nullopt),
        request.title,
        created_at,
        thread_id
    );
  });
  return {true, {std::move(thread_id)}};
}

AiThreadPatchResponse patch_ai_threads_thread_id(
    holder::platform::Db& db,
    std::string thread_id,
    AiThreadUpdateRequest request
) {
  const auto thread = require_thread(db, thread_id);
  holder::index::FtsIndexer fts(db);
  // Move it first, as that can be refused.
  if (request.card_id && *request.card_id != thread.parent_card_id)
    place([&] {
      holder::card::CardStore(db, &fts)
          .move(thread_id, true, *request.card_id, std::nullopt, request.updated_at);
    });
  if (request.title && *request.title) {
    holder::card::CardTextChange change;
    change.title = **request.title;
    change.updated_at = request.updated_at;
    holder::card::CardStore(db, &fts).save_text(thread.project_id, thread_id, change);
  }
  return {true, {std::move(thread_id)}};
}

AiThreadPatchResponse delete_ai_threads_thread_id(holder::platform::Db& db, std::string thread_id) {
  require_thread(db, thread_id);
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore(db, &fts).trash(thread_id, support::now_epoch_seconds());
  return {true, {std::move(thread_id)}};
}

} // namespace holder::api
