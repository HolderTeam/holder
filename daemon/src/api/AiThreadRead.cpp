#include "api/AiThreadRead.h"

#include "ai/Conversations.h"
#include "api/CoreErrors.h"
#include "index/FtsIndexer.h"
#include "project/ProjectRepo.h"
#include "sync/UnreadProject.h"

#include <optional>
#include <string>

namespace holder::api {
namespace {

AiThread thread_item(const holder::model::Card& thread) {
  return {
      thread.card_id,
      thread.project_id,
      std::optional<std::optional<std::string>>{std::in_place, thread.parent_card_id},
      thread.title,
      thread.created_at,
      thread.updated_at,
  };
}

} // namespace

AiThreadListResponse get_ai_threads(holder::platform::Db& db, std::string project_id) {
  // A project without its key would look as if it had no conversations.
  holder::contract::with_contract_errors([&] {
    holder::index::FtsIndexer fts(db);
    if (const auto project = holder::project::ProjectRepo(db).get(project_id))
      holder::sync::read_unread_project(db, &fts, *project);
  });
  AiThreadListResponse response{true, {}};
  for (const auto& thread : holder::ai::list_conversations(db, project_id)) {
    response.data.push_back(thread_item(thread));
  }
  return response;
}

AiThreadGetResponse get_ai_thread(holder::platform::Db& db, std::string thread_id) {
  const auto thread = holder::ai::find_conversation(db, thread_id);
  if (!thread) throw AiThreadNotFound{};
  return {true, thread_item(*thread)};
}

} // namespace holder::api
