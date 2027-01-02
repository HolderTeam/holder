#include "home/FollowHome.h"

#include "home/Home.h"
#include "home/MergeHome.h"
#include "home/ProjectList.h"
#include "home/UseHome.h"
#include "model/ConflictError.h"
#include "platform/PathText.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/RestoredBackups.h"
#include "sync/ProjectSyncOperation.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <stdexcept>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::ConflictError;
using holder::model::Project;

bool syncs(const Project& project) {
  return project.git_remote_url && !project.git_remote_url->empty();
}

bool waits_for_first_sync(const Project& project) {
  return fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath);
}

// Where [home] went. Two devices can each have made their Home part of the other's before hearing
// of it. Then the one with the lower ID stays, whichever of them this is.
std::optional<HomeRecord> moved_to(const Project& home) {
  auto listed = list_home_records(home, kMovedRecords);
  for (auto& record : listed.records) {
    if (record.id == home.project_id) continue;
    if (home.project_id < record.id && get_home_record(home, kTakenInRecords, record.id)) continue;
    return std::move(record);
  }
  return std::nullopt;
}

std::optional<Project> own_home(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto own = std::ranges::find_if(projects, is_home);
  return own == projects.end() ? std::nullopt : std::make_optional(*own);
}

bool has_key(const Project& home) {
  try {
    (void
    )holder::privacy::load_project_key_bytes(home.project_id, home.project_key_id.value_or(""));
    return true;
  } catch (const holder::privacy::PrivacyError& error) {
    if (error.code() == holder::privacy::PrivacyErrorCode::KeyMaterialMissing) return false;
    throw;
  }
}

// Not a Home this device has only joined: nobody was told about that one yet.
bool is_merging(holder::platform::Db& db) {
  return std::ranges::any_of(holder::project::ProjectRepo(db).list(), is_taking_in);
}

} // namespace

bool tell_other_devices(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& chosen_id,
    long long now
) {
  const holder::project::ProjectRepo projects(db);
  const auto chosen = projects.get(chosen_id);
  const auto own = own_home(db);
  if (!chosen || !own || own->project_id == chosen_id || !syncs(*own)) return false;
  // use_home says what is wrong with these, or deals with them itself.
  if (waits_for_first_sync(*chosen) || waits_for_first_sync(*own) || !is_marked_home(*chosen) ||
      is_merging(db) || holder::project::is_unread(path_from_utf8(own->root_path)) ||
      !has_key(*own))
    return false;
  if (!syncs(*chosen))
    throw ConflictError("that Home doesn't sync, so your other devices couldn't follow");
  check_can_be_moved(*own);

  const auto sync = [&](const std::string& id, bool pull) {
    const auto result = holder::sync::run_project_sync(
        db,
        fts,
        git,
        id,
        {.pull = pull, .push = true, .branch = "", .now = now}
    );
    if (result.succeeded()) return;
    const auto why = result.pull.error_message ? result.pull.error_message
                                               : result.push.error_message;
    // Not a conflict: it can work the next time.
    throw std::runtime_error(
        "both Homes have to sync before they can become one: " + why.value_or("try again")
    );
  };
  sync(chosen_id, true);
  if (const auto there = moved_to(*chosen))
    throw ConflictError(
        there->id == own->project_id
            ? "that Home is becoming part of this device's own"
            : "that Home has become part of another one, so use that one instead"
    );
  sync(own->project_id, true);
  if (is_merging(db)) return false; // Another device had moved it there, and this one follows.
  if (const auto there = moved_to(*own); there && there->id != chosen_id)
    throw ConflictError("this device's Home has just become part of another one");
  check_is_saved(*own);
  // The same again if it is there, which saves it if Holder was stopped before it had.
  auto record = get_home_record(*own, kMovedRecords, chosen_id);
  if (!record) record = record_for_other_devices(db, git, *own, *projects.get(chosen_id), now);
  {
    // Removing the chosen Home looks for the record under the same lock (is_moving_to).
    const auto lock = git.lock_operation(path_from_utf8(own->root_path));
    if (!projects.get(chosen_id)) throw ConflictError("that Home isn't on this device any more");
    put_home_record(git, *own, kMovedRecords, chosen_id, std::move(*record));
  }
  sync(own->project_id, false);
  return true;
}

void push_own_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    long long now
) {
  if (const auto own = own_home(db))
    (void)holder::sync::run_project_sync(
        db,
        fts,
        git,
        own->project_id,
        {.pull = false, .push = true, .branch = "", .now = now}
    );
}

void sync_own_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    long long now
) {
  const auto own = own_home(db);
  if (!own) return;
  const auto result = holder::sync::run_project_sync(
      db,
      fts,
      git,
      own->project_id,
      {.pull = true, .push = true, .branch = "", .now = now}
  );
  if (!result.succeeded()) throw NotSentYet();
}

void follow_home(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& home,
    long long now
) {
  try {
    if (!is_home(home) || waits_for_first_sync(home) || home_to_finish(db)) return;
    const auto there = moved_to(home);
    if (!there) return;
    auto kept = holder::project::ProjectRepo(db).get(there->id);
    if (!kept) kept = open_from_record(db, git, home, there->id, there->body, now);
    take_in_later(*kept, home.project_id);
    spdlog::info("Home has become part of {}, which is fetched next", there->id);
  } catch (const std::exception& error) {
    spdlog::warn("Can't follow Home to where it went yet: {}", error.what());
  }
}

void take_in_what_is_here(holder::platform::Db& db, const Project& home) {
  if (!is_home(home) || is_taking_in(home)) return;
  const holder::project::ProjectRepo projects(db);
  for (const auto& record : list_home_records(home, kTakenInRecords).records) {
    const auto other = projects.get(record.id);
    if (!other || !is_marked_home(*other)) continue;
    take_in_later(home, other->project_id);
    return;
  }
}

bool is_moving_to(holder::platform::Db& db, const std::string& project_id) {
  const auto own = own_home(db);
  if (!own || own->project_id == project_id || !has_key(*own)) return false;
  const auto there = moved_to(*own);
  return there && there->id == project_id;
}

bool looks_like_home(const Project& project) {
  const fs::path root(path_from_utf8(project.root_path));
  return fs::exists(root / kHomeMarkPath) || fs::exists(root / kJoinedHomePath) ||
         is_taking_in(project);
}

std::optional<std::filesystem::path> own_home_folder(holder::platform::Db& db) {
  const auto own = own_home(db);
  return own ? std::make_optional(path_from_utf8(own->root_path)) : std::nullopt;
}

namespace {

bool has_taken_in(const Project& project, const Project& own) {
  return get_home_record(project, kTakenInRecords, own.project_id).has_value();
}

bool was_restored_into(const Project& project, const Project& own) {
  return std::ranges::any_of(holder::project::restored_backups(own), [&](const auto& backup) {
    return backup.project_id == project.project_id ||
           get_home_record(project, kTakenInRecords, backup.project_id).has_value();
  });
}

bool is_another(const Project& project, const std::optional<Project>& own) {
  return own && own->project_id != project.project_id && is_marked_home(project);
}

} // namespace

bool shares_cards_with_own_home(holder::platform::Db& db, const Project& project) {
  const auto own = own_home(db);
  return is_another(project, own) && has_taken_in(project, *own);
}

bool has_cards_restored_here(holder::platform::Db& db, const Project& project) {
  const auto own = own_home(db);
  return is_another(project, own) && was_restored_into(project, *own);
}

bool waits_for_own_home(const Project& project, const Project& own) {
  return is_another(project, own) &&
         (has_taken_in(project, own) || was_restored_into(project, own));
}

} // namespace holder::home
