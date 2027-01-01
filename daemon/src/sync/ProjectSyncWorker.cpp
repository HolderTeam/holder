#include "sync/ProjectSyncWorker.h"
#include "card/CardStore.h"
#include "core/ActivityTracker.h"

#include "git/GitOps.h"
#include "git/RepoSyncMetrics.h"
#include "index/FtsIndexer.h"
#include "platform/Db.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "sync/ProjectSyncOperation.h"
#include "sync/ProjectSyncPolicy.h"

#include <git2.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <thread>

namespace holder::sync {
namespace {

std::atomic<bool> g_fail_post_pull_metrics_for_tests{false};
std::atomic<bool> g_fail_post_push_metrics_for_tests{false};

holder::project::ProjectSyncActivityUpdate activity_update_from_metrics(
    const holder::git::RepoSyncMetrics& metrics,
    long long now
) {
  return {
      .uncommitted_changes_count = metrics.uncommitted_changes_count,
      .unpushed_commits_count = metrics.unpushed_commits_count,
      .updated_at = now
  };
}

// True when the repository's current branch has a remote-tracking ref for `remote`. Without one
// the unpushed-commit count is unknown rather than zero, so a final push cannot rely on it.
bool has_remote_tracking_ref(const std::filesystem::path& repo_dir, const std::string& remote) {
  git_libgit2_init();
  bool found = false;
  git_repository* repo = nullptr;
  git_reference* head = nullptr;
  git_reference* tracking = nullptr;
  if (git_repository_open(&repo, repo_dir.string().c_str()) == 0 &&
      git_repository_head(&head, repo) == 0) {
    const char* branch = nullptr;
    if (git_branch_name(&branch, head) == 0 && branch != nullptr) {
      const std::string name = "refs/remotes/" + remote + "/" + branch;
      found = git_reference_lookup(&tracking, repo, name.c_str()) == 0;
    }
  }
  if (tracking != nullptr) git_reference_free(tracking);
  if (head != nullptr) git_reference_free(head);
  if (repo != nullptr) git_repository_free(repo);
  git_libgit2_shutdown();
  return found;
}

} // namespace

ProjectSyncWorker::ProjectSyncWorker(
    std::filesystem::path db_path,
    ProjectSyncWorkerIntervals intervals,
    MakeCredentials make_credentials,
    SomebodyHere somebody_here,
    FinishHome finish_home,
    ProjectShown project_shown
)
    : db_path_(std::move(db_path)),
      make_credentials_(std::move(make_credentials)),
      push_interval_seconds_(intervals.push_interval_seconds),
      pull_interval_seconds_(intervals.pull_interval_seconds),
      poll_interval_seconds_(intervals.poll_interval_seconds),
      changes_push_interval_seconds_(intervals.changes_push_interval_seconds),
      open_pull_interval_seconds_(intervals.open_pull_interval_seconds),
      somebody_here_(std::move(somebody_here)),
      finish_home_(std::move(finish_home)),
      project_shown_(std::move(project_shown)),
      shown_pull_interval_seconds_(intervals.shown_pull_interval_seconds),
      quiet_(intervals.quiet_seconds),
      longest_wait_(intervals.longest_wait_seconds) {}

void ProjectSyncWorker::run(const holder::core::SignalHandler& signals) {
  // Only syncing that is actually due counts as activity (see below). Waking up to find nothing
  // to do must not, or a daemon started with --idle-exit could never be quiet for longer than
  // the poll interval.
  try {
    run_startup_pull_pass();
  } catch (const std::exception& ex) {
    spdlog::warn("sync worker startup pull pass failed: {}", ex.what());
  }
  try {
    run_startup_repair_pass();
  } catch (const std::exception& ex) {
    spdlog::warn("sync worker startup repair pass failed: {}", ex.what());
  }

  while (!signals.is_requested()) {
    try {
      // First, so that nothing committed during the cycle is missed.
      watch_for_commits();
      run_push_cycle();
    } catch (const std::exception& ex) {
      spdlog::warn("sync worker push cycle failed: {}", ex.what());
    }

    int slept = 0;
    while (!signals.is_requested() && slept < poll_interval_seconds_) {
      std::this_thread::sleep_for(std::chrono::seconds(1));
      slept += 1;
      try {
        sync_changed_and_shown();
      } catch (const std::exception& ex) {
        // The regular cycle comes to them.
        spdlog::warn("sync of a project in use failed: {}", ex.what());
      }
    }
  }
}

void ProjectSyncWorker::watch_for_commits() {
  holder::platform::Db db;
  db.open(db_path_, holder::platform::DbOpen::ExistingOnly);
  std::vector<std::pair<std::string, std::filesystem::path>> projects;
  for (const auto& project : holder::project::ProjectRepo(db).list()) {
    if (project.git_remote_url.value_or("").empty()) continue;
    projects.emplace_back(project.project_id, project.root_path);
  }
  new_commits_.watch(projects);
}

void ProjectSyncWorker::sync_changed_and_shown() {
  for (const auto& id : new_commits_.settled(quiet_, longest_wait_))
    run_push_cycle(Cycle::Changed, id);

  auto shown = project_shown_ ? project_shown_() : std::string();
  if (shown != shown_) {
    shown_ = std::move(shown);
    shown_looked_at_.reset();
  }
  const auto now = std::chrono::steady_clock::now();
  if (shown_.empty() ||
      (shown_looked_at_ &&
       now - *shown_looked_at_ < std::chrono::seconds(shown_pull_interval_seconds_)))
    return;
  shown_looked_at_ = now;
  run_push_cycle(Cycle::Shown, shown_);
}

void ProjectSyncWorker::set_fail_post_pull_metrics_for_tests(bool enabled) {
  g_fail_post_pull_metrics_for_tests.store(enabled, std::memory_order_relaxed);
}

void ProjectSyncWorker::set_fail_post_push_metrics_for_tests(bool enabled) {
  g_fail_post_push_metrics_for_tests.store(enabled, std::memory_order_relaxed);
}

long long ProjectSyncWorker::now_epoch_seconds() const {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch()
  )
      .count();
}

void ProjectSyncWorker::run_startup_pull_pass() {
  holder::platform::Db db;
  db.open(db_path_, holder::platform::DbOpen::ExistingOnly);
  holder::index::FtsIndexer fts(db);
  holder::project::ProjectRepo projects(db);
  holder::project::ProjectSyncRepo sync(db);
  holder::git::RealGitOps git;
  if (make_credentials_) git.set_credential_provider(make_credentials_());

  const auto now = now_epoch_seconds();
  for (const auto& project : projects.list()) {
    if (!project.git_remote_url.has_value() || project.git_remote_url->empty()) {
      continue;
    }
    {
      auto operation = git.lock_operation(project.root_path);
      try {
        git.open_or_init(project.root_path);
        git.set_remote("origin", project.git_remote_url.value());
        const auto metrics = holder::git::inspect_repo_sync_metrics(project.root_path, "origin");
        sync.update_activity_counts(project.project_id, activity_update_from_metrics(metrics, now));
      } catch (const std::exception& ex) {
        // LCOV_EXCL_START: exercised failure path; spdlog compiles to an uncovered inline guard.
        spdlog::warn(
            "sync worker startup metrics refresh failed for {}: {}",
            project.project_id,
            ex.what()
        );
        // LCOV_EXCL_STOP
      }
    }
    // One before it may have been a Home that took this one in.
    if (!projects.get(project.project_id)) continue;
    const auto current = sync.get(project.project_id);
    if (current.has_value() && current->last_pull_at.has_value()) {
      continue;
    }
    // A daemon started with --idle-exit must not stop in the middle of a sync.
    const auto activity_scope = holder::core::activity().begin();
    (void)holder::sync::run_project_sync(
        db,
        &fts,
        git,
        project.project_id,
        {.pull = true,
         .push = false,
         .push_after_failed_pull = false,
         .branch = "", // LCOV_EXCL_LINE: aggregate-initializer cleanup duplicate.
         .set_upstream = true,
         .now = now,
         .finish_home = finish_home(db, fts, git)}
    );
    try {
      auto operation = git.lock_operation(project.root_path);
      const auto metrics = holder::git::inspect_repo_sync_metrics(project.root_path, "origin");
      sync.update_activity_counts(project.project_id, activity_update_from_metrics(metrics, now));
    } catch (const std::exception& ex) {
      // LCOV_EXCL_START: exercised failure path; spdlog compiles to an uncovered inline guard.
      spdlog::warn(
          "sync worker startup post-pull metrics refresh failed for {}: {}",
          project.project_id,
          ex.what()
      );
      // LCOV_EXCL_STOP
    }
  }
}

void ProjectSyncWorker::run_startup_repair_pass() {
  holder::platform::Db db;
  db.open(db_path_, holder::platform::DbOpen::ExistingOnly);
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore store(db, &fts);
  for (const auto& project : holder::project::ProjectRepo(db).list()) {
    try {
      // Planning reads only the database; only a project with hidden cards is written.
      if (store.plan_hierarchy_repair(project.project_id).placements.empty()) continue;
      const auto activity_scope = holder::core::activity().begin();
      const auto plan = store.repair_hierarchy(project.project_id, now_epoch_seconds());
      spdlog::info( // LCOV_EXCL_LINE: GCC records only unused inline cleanup here; startup repair
                    // is tested.
          "made {} hidden card(s) reachable again in project {}",
          plan.moved_card_ids.size(),
          project.project_id
      );
      if (!plan.cycle_card_ids.empty()) {
        spdlog::warn( // LCOV_EXCL_LINE: GCC records only unused inline cleanup here; preserved
                      // parent cycles are tested.
            "project {} has {} card(s) in parent cycles; repair leaves them alone",
            project.project_id,
            plan.cycle_card_ids.size()
        );
      }
    } catch (const std::exception& ex) {
      // A locked encrypted project is repaired once it can be: on a later start or pull.
      spdlog::warn("hierarchy repair skipped for {}: {}", project.project_id, ex.what());
    }
  }
}

std::function<void(const std::string&)> ProjectSyncWorker::finish_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    holder::git::GitOps& git
) const {
  if (!finish_home_) return {};
  return [&](const std::string& project_id) {
    finish_home_(db, fts, git, project_id);
  };
}

int ProjectSyncWorker::run_final_push() { return run_push_cycle(Cycle::Final); }

int ProjectSyncWorker::run_push_cycle(Cycle cycle, const std::string& only) {
  const bool final_push = cycle == Cycle::Final;
  int pushes_attempted = 0;
  holder::platform::Db db;
  db.open(db_path_, holder::platform::DbOpen::ExistingOnly);
  holder::index::FtsIndexer fts(db);
  holder::project::ProjectRepo projects(db);
  holder::project::ProjectSyncRepo sync(db);
  holder::git::RealGitOps git;
  if (make_credentials_) git.set_credential_provider(make_credentials_());

  const auto now = now_epoch_seconds();
  const int pull_interval_seconds =
      cycle == Cycle::Shown ? std::min(shown_pull_interval_seconds_, pull_interval_seconds_)
      : somebody_here_ && somebody_here_()
          ? std::min(open_pull_interval_seconds_, pull_interval_seconds_)
          : pull_interval_seconds_;
  for (const auto& project : projects.list()) {
    if (!only.empty() && project.project_id != only) continue;
    if (!project.git_remote_url.has_value() || project.git_remote_url->empty()) {
      continue;
    }
    int unpushed_commits = 0;
    bool push_state_known = false;
    {
      auto operation = git.lock_operation(project.root_path);
      try {
        git.open_or_init(project.root_path);
        git.set_remote("origin", project.git_remote_url.value());
        const auto metrics = holder::git::inspect_repo_sync_metrics(project.root_path, "origin");
        unpushed_commits = metrics.unpushed_commits_count;
        push_state_known = final_push && has_remote_tracking_ref(project.root_path, "origin");
        sync.update_activity_counts(project.project_id, activity_update_from_metrics(metrics, now));
      } catch (const std::exception& ex) {
        // LCOV_EXCL_START: exercised failure path; spdlog compiles to an uncovered inline guard.
        spdlog::warn(
            "sync worker metrics refresh failed for {}: {}",
            project.project_id,
            ex.what()
        );
        // LCOV_EXCL_STOP
        continue;
      }
    }

    const auto state = sync.get(project.project_id);
    // A final push ignores the interval, since the daemon is about to stop, but not the back-off
    // after a failed push. It skips a project only when the count of unpushed commits is known
    // and zero; with no remote-tracking ref the count says nothing, so the push decides.
    const int push_interval_seconds =
        final_push || (cycle == Cycle::Changed && unpushed_commits > 0) ? 0
        : unpushed_commits > 0 ? std::min(changes_push_interval_seconds_, push_interval_seconds_)
                               : push_interval_seconds_;
    const bool push_due =
        (!final_push || unpushed_commits > 0 || !push_state_known) &&
        should_attempt_push( // LCOV_EXCL_LINE: aggregate initializer bookkeeping.
            {.last_push_at = state.has_value() ? state->last_push_at : std::optional<long long>{},
             .next_retry_at = state.has_value() ? state->next_retry_at : std::optional<long long>{},
             .now = now,
             .push_interval_seconds = push_interval_seconds}
        );
    const bool pull_due = !final_push &&
                          should_attempt_pull( // LCOV_EXCL_LINE: aggregate initializer bookkeeping.
                              {.last_pull_at = state.has_value() ? state->last_pull_at
                                                                 : std::optional<long long>{},
                               .next_pull_retry_at = state.has_value() ? state->next_pull_retry_at
                                                                       : std::optional<long long>{},
                               .now = now,
                               .pull_interval_seconds = pull_interval_seconds,
                               .before_push = push_due && unpushed_commits > 0}
                          );
    if (!pull_due && !push_due) continue;

    // One before it may have been a Home that took this one in.
    if (!projects.get(project.project_id)) continue;

    // Held until this project is done, so a daemon started with --idle-exit does not stop in the
    // middle of a sync.
    const auto activity_scope = holder::core::activity().begin();

    if (final_push) {
      spdlog::info(
          "final push: pushing project {} before exiting ({} unpushed commit(s) known).",
          project.project_id,
          unpushed_commits
      );
    }
    if (push_due) ++pushes_attempted;
    // Sending pulls too, and the next look counts from there.
    if (pull_due && project.project_id == shown_)
      shown_looked_at_ = std::chrono::steady_clock::now();

    const auto sync_result = holder::sync::run_project_sync(
        db,
        &fts,
        git,
        project.project_id,
        {.pull = pull_due,
         .push = push_due,
         .push_after_failed_pull = true,
         .branch = "", // LCOV_EXCL_LINE: aggregate-initializer cleanup duplicate.
         .set_upstream = true,
         .now = now,
         .may_keep_index = !final_push,
         .finish_home = finish_home(db, fts, git)}
    );

    if (final_push && push_due) {
      const auto status = sync_result.push.status;
      if (status == holder::git::PushStatus::Pushed ||
          status == holder::git::PushStatus::UpToDate) {
        spdlog::info("final push of project {} done.", project.project_id);
      } else {
        spdlog::warn( // LCOV_EXCL_LINE: GCC records only unused inline cleanup here; failed final
                      // pushes are tested.
            "final push of project {} did not complete ({}): {}. The commits stay local and will be pushed on the next run.",
            project.project_id,
            holder::git::push_status_name(status),
            sync_result.push.error_message.value_or("no details")
        );
      }
    }

    if (pull_due) {
      try {
        if (g_fail_post_pull_metrics_for_tests.load(std::memory_order_relaxed)) {
          throw std::runtime_error("forced post-pull metrics failure for tests");
        }
        auto operation = git.lock_operation(project.root_path);
        const auto metrics = holder::git::inspect_repo_sync_metrics(project.root_path, "origin");
        sync.update_activity_counts(project.project_id, activity_update_from_metrics(metrics, now));
      } catch (const std::exception& ex) {
        // LCOV_EXCL_START: exercised failure path; spdlog compiles to an uncovered inline guard.
        spdlog::warn(
            "sync worker post-pull metrics refresh failed for {}: {}",
            project.project_id,
            ex.what()
        );
        // LCOV_EXCL_STOP
      }
    }

    if (!push_due) continue;
    try {
      if (g_fail_post_push_metrics_for_tests.load(std::memory_order_relaxed)) {
        throw std::runtime_error("forced post-push metrics failure for tests");
      }
      auto operation = git.lock_operation(project.root_path);
      const auto metrics = holder::git::inspect_repo_sync_metrics(project.root_path, "origin");
      sync.update_activity_counts(project.project_id, activity_update_from_metrics(metrics, now));
    } catch (const std::exception& ex) {
      // LCOV_EXCL_START: exercised failure path; spdlog compiles to an uncovered inline guard.
      spdlog::warn(
          "sync worker post-push metrics refresh failed for {}: {}",
          project.project_id,
          ex.what()
      );
      // LCOV_EXCL_STOP
    }
  }
  return pushes_attempted;
}

} // namespace holder::sync
