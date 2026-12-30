#include "api/AiThreadWrite.h"

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadDurability.h"
#include "ai/AiThreadRepo.h"
#include "api/AiThreadRead.h"
#include "api/CoreErrors.h"
#include "api/support/Time.h"
#include "card/CardRepo.h"
#include "card/LinkRepo.h"
#include "git/RepoLocks.h"
#include "index/FtsIndexer.h"
#include "platform/Tx.h"
#include "project/ProjectRepo.h"
#include "sync/UnreadProject.h"

#include <mutex>
#include <utility>

namespace holder::api {
namespace {

// The schema's foreign key: a thread can only be attached to a card that exists.
void require_card(holder::platform::Db& db, const std::optional<std::string>& card_id) {
  if (card_id && !holder::card::CardRepo(db).get(*card_id))
    throw std::invalid_argument("Card not found.");
}

holder::model::AiThread require_thread(
    holder::ai::AiThreadRepo& repo,
    const std::string& thread_id
) {
  auto thread = repo.get(thread_id);
  if (!thread) throw AiThreadNotFound{};
  return std::move(*thread);
}

} // namespace

AiThreadCreateResponse post_ai_threads(
    holder::platform::Db& db,
    const std::function<std::string()>& uuid_v4,
    AiThreadCreateRequest request
) {
  holder::model::AiThread thread;
  thread.thread_id = request.thread_id.value_or(std::nullopt).value_or("");
  if (thread.thread_id.empty()) thread.thread_id = uuid_v4();
  thread.project_id = std::move(request.project_id);
  thread.title = std::move(request.title);
  thread.card_id = request.card_id.value_or(std::nullopt);
  thread.created_at = request.created_at.value_or(std::nullopt).value_or(0);
  if (thread.created_at <= 0) thread.created_at = support::now_epoch_seconds();
  thread.updated_at = request.updated_at.value_or(std::nullopt).value_or(0);
  if (thread.updated_at <= 0) thread.updated_at = thread.created_at;

  const auto project = holder::project::ProjectRepo(db).get(thread.project_id);
  if (!project) throw std::invalid_argument("Project not found.");
  holder::contract::with_contract_errors([&] {
    holder::index::FtsIndexer fts(db);
    holder::sync::read_unread_project(db, &fts, *project);
  });
  require_card(db, thread.card_id);
  const auto mutex = holder::git::repo_mutex_for(project->root_path);
  const std::lock_guard lock(*mutex);
  holder::ai::AiThreadRepo repo(db);
  if (repo.get(thread.thread_id)) throw holder::model::ConflictError("ai thread already exists");
  holder::ai::checked_ai_thread_manifest_path(project->root_path, thread.thread_id);
  holder::ai::create_ai_thread(db, thread);
  return {true, {std::move(thread.thread_id)}};
}

AiThreadPatchResponse patch_ai_threads_thread_id(
    holder::platform::Db& db,
    std::string thread_id,
    AiThreadUpdateRequest request
) {
  holder::ai::AiThreadRepo repo(db);
  const auto thread = require_thread(repo, thread_id);
  if (request.card_id) require_card(db, *request.card_id);
  holder::ai::write_ai_metadata(db, thread.project_id, [&] {
    if (request.title && *request.title)
      repo.update_title(thread_id, **request.title, request.updated_at);
    else
      repo.touch_updated(thread_id, request.updated_at);
    if (request.card_id) repo.update_card_id(thread_id, *request.card_id);
    holder::ai::persist_ai_thread(db, require_thread(repo, thread_id));
  });
  return {true, {std::move(thread_id)}};
}

AiThreadPatchResponse delete_ai_threads_thread_id(holder::platform::Db& db, std::string thread_id) {
  holder::ai::AiThreadRepo repo(db);
  const auto thread = require_thread(repo, thread_id);
  const auto messages = holder::ai::AiMessageRepo(db, nullptr).list_by_thread(thread_id);
  holder::ai::remove_ai_thread_files(db, thread);
  holder::platform::Tx tx(db);
  holder::index::FtsIndexer fts(db);
  holder::card::LinkRepo links(db);
  for (const auto& message : messages) {
    fts.delete_message(message.message_id);
    links.delete_links_from(thread.project_id, message.message_id);
    links.delete_links_to_typed(thread.project_id, message.message_id, "ai_message");
  }
  repo.remove(thread_id);
  tx.commit();
  return {true, {std::move(thread_id)}};
}

} // namespace holder::api
