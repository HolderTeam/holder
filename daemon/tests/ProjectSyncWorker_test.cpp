#include "sync/ProjectSyncWorker.h"

#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "git/GitRepo.h"
#include "git/RemoteGit.h"
#include "index/FtsIndexer.h"
#include "model/Card.h"
#include "model/Project.h"
#include "platform/Signal.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "project/Rebuilder.h"
#include "sync/ProjectSyncOperation.h"

#include "GitRemoteTestSupport.h"
#include "core/ActivityTracker.h"
#include "http_test_helpers.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <csignal>
#include <functional>
#include <optional>
#include <stdexcept>
#include <thread>

namespace {

constexpr char kSeedCardId[] = "11111111-1111-4111-8111-111111111111";

class SyncWorkerHookGuard {
 public:
  SyncWorkerHookGuard() = default;
  ~SyncWorkerHookGuard() {
    holder::sync::ProjectSyncWorker::set_fail_post_pull_metrics_for_tests(false);
    holder::sync::ProjectSyncWorker::set_fail_post_push_metrics_for_tests(false);
  }
};

void run_worker_for_seconds(const std::filesystem::path& db_path, int seconds) {
  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(
      db_path,
      {.push_interval_seconds = 2000000000, .pull_interval_seconds = 1, .poll_interval_seconds = 1}
  );
  std::thread thread([&worker, &signals]() {
    worker.run(signals);
  });
  std::this_thread::sleep_for(std::chrono::seconds(seconds));
  std::raise(SIGTERM);
  thread.join();
}

void run_worker_with_intervals_for_seconds(
    const std::filesystem::path& db_path,
    int push_interval_seconds,
    int pull_interval_seconds,
    int poll_interval_seconds,
    int seconds
) {
  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(
      db_path,
      {.push_interval_seconds = push_interval_seconds,
       .pull_interval_seconds = pull_interval_seconds,
       .poll_interval_seconds = poll_interval_seconds}
  );
  std::thread thread([&worker, &signals]() {
    worker.run(signals);
  });
  std::this_thread::sleep_for(std::chrono::seconds(seconds));
  std::raise(SIGTERM);
  thread.join();
}

std::optional<holder::model::ProjectSyncState> load_sync_state(
    const std::filesystem::path& db_path,
    const std::string& project_id
) {
  holder::platform::Db db;
  db.open(db_path);
  holder::project::ProjectSyncRepo sync(db);
  return sync.get(project_id);
}

constexpr holder::sync::ProjectSyncWorkerIntervals kPullIntervals{
    .push_interval_seconds = 2000000000,
    .pull_interval_seconds = 1,
    .poll_interval_seconds = 1
};
constexpr holder::sync::ProjectSyncWorkerIntervals kPushIntervals{
    .push_interval_seconds = 0,
    .pull_interval_seconds = 3600,
    .poll_interval_seconds = 1
};

// Runs the worker until [done] holds, checked every 100 ms, then stops it. A busy CI runner can
// take several seconds to reach a sync, so the worker gets up to 30 seconds before the test's own
// checks report what is missing.
void run_worker_until(
    const std::filesystem::path& db_path,
    holder::sync::ProjectSyncWorkerIntervals intervals,
    const std::function<bool()>& done
) {
  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(db_path, intervals);
  std::thread thread([&worker, &signals]() {
    worker.run(signals);
  });
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  try {
    while (!done() && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
  } catch (...) {
    // Stop and join the worker before the failure unwinds, or the thread's destructor terminates.
    std::raise(SIGTERM);
    thread.join();
    throw;
  }
  std::raise(SIGTERM);
  thread.join();
}

// Runs only the worker's startup passes, pull then repair: stopped before it starts, the worker
// finishes them and returns without entering its loop.
void run_worker_startup(const std::filesystem::path& db_path) {
  holder::core::SignalHandler signals;
  signals.request_stop(SIGTERM);
  holder::sync::ProjectSyncWorker(db_path, kPullIntervals).run(signals);
}

// Whether the project's sync state exists and [check] holds for it.
std::function<bool()> sync_state_where(
    const std::filesystem::path& db_path,
    std::string project_id,
    std::function<bool(const holder::model::ProjectSyncState&)> check
) {
  return [db_path, project_id = std::move(project_id), check = std::move(check)] {
    const auto state = load_sync_state(db_path, project_id);
    return state && check(*state);
  };
}

bool has_pull_status(const holder::model::ProjectSyncState& state) {
  return state.last_pull_status.has_value();
}

bool has_push_status(const holder::model::ProjectSyncState& state) {
  return state.last_push_status.has_value();
}

long long now_epoch_seconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch()
  )
      .count();
}

void create_project(
    holder::project::ProjectRepo& projects,
    const std::string& project_id,
    const std::filesystem::path& root_path,
    const std::string& remote,
    const std::string& privacy_mode = "plain"
) {
  holder::model::Project project;
  project.project_id = project_id;
  project.name = "Project";
  project.root_path = root_path.string();
  project.git_remote_url = remote;
  project.privacy_mode = privacy_mode;
  project.created_at = 1;
  project.updated_at = 1;
  projects.create(project);
}

// Writes a real, well-formed card (front matter and all) into repo_dir's git history, so a real
// pull that reconciles the SQLite index against it (see reconcile_index_after_pull) doesn't trip
// over content that was never a real card to begin with. Uses its own throwaway DB purely as
// CardStore's bookkeeping target -- only the resulting git commit in repo_dir is what the test
// actually seeds with. Returns that throwaway DB's path, so a caller that wants to make a
// further real (front-matter-correct) edit to the same card can reopen it and use CardStore
// again rather than hand-rolling front matter itself.
std::filesystem::path seed_real_card(
    const std::filesystem::path& repo_dir,
    const std::string& project_id,
    const std::string& title,
    const std::string& content
) {
  std::filesystem::path seed_db_path = repo_dir.string() + "-seed.db";
  auto db = holder::test::open_db_with_schema(seed_db_path);
  holder::index::FtsIndexer fts(db);
  holder::project::ProjectRepo projects(db);

  holder::model::Project project;
  project.project_id = project_id;
  project.name = "Project";
  project.root_path = repo_dir.string();
  project.privacy_mode = "plain";
  project.created_at = 1;
  project.updated_at = 1;
  projects.create(project);

  holder::model::Card card;
  card.card_id = kSeedCardId;
  card.project_id = project_id;
  card.title = title;
  holder::card::CardStore(db, &fts).create(card, content);
  return seed_db_path;
}

} // namespace

TEST_CASE("A failing check stops the worker and reaches the test", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  { auto db = holder::test::open_db_with_schema(db_path); }
  CHECK_THROWS_AS(
      run_worker_until(
          db_path,
          kPullIntervals,
          []() -> bool {
            throw std::runtime_error("check");
          }
      ),
      std::runtime_error
  );
}

TEST_CASE("ProjectSyncWorker repairs hidden cards at startup", "[sync][worker][repair]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const std::string parent = "55555555-5555-4555-8555-555555555551";
  const std::string child = "55555555-5555-4555-8555-555555555552";
  const std::string cycle_a = "55555555-5555-4555-8555-555555555553";
  const std::string cycle_b = "55555555-5555-4555-8555-555555555554";
  bool preserve_cycle = false;
  bool reject_repair = false;
  SECTION("ordinary repair") {}
  SECTION("a separate parent cycle is preserved") { preserve_cycle = true; }
  SECTION("a rejected repair leaves the original hierarchy intact") { reject_repair = true; }
  {
    auto db = holder::test::open_db_with_schema(db_path);
    // No remote: the startup repair covers every project, not only synced ones.
    holder::test::create_project(db, "local-only", (dir / "repo").string());
    holder::index::FtsIndexer fts(db);
    holder::card::CardStore store(db, &fts);
    holder::test::create_card_fixture(store, parent, "local-only", "Parent", "parent", 10);
    holder::test::create_card_fixture(store, child, "local-only", "Child", "child", 11, parent);
    // A parent trashed while the daemon was not running, leaving the child hidden.
    holder::card::CardRepo(db).soft_delete(parent, 20, 20);
    if (preserve_cycle) {
      holder::test::create_card_fixture(store, cycle_a, "local-only", "Cycle A", "a", 12);
      holder::test::create_card_fixture(store, cycle_b, "local-only", "Cycle B", "b", 13, cycle_a);
      holder::card::CardRepo(db).move(cycle_a, cycle_b, 1, 21);
    }
    if (reject_repair) {
      db.exec("CREATE TRIGGER reject_repair BEFORE UPDATE OF parent_card_id ON cards "
              "BEGIN SELECT RAISE(ABORT, 'fixture rejects hierarchy repair'); END");
    }
  }

  run_worker_startup(db_path);

  auto db = holder::test::open_db_with_schema(db_path);
  holder::card::CardRepo cards(db);
  const auto repaired_child = cards.get(child);
  REQUIRE(repaired_child);
  if (reject_repair) {
    CHECK(repaired_child->parent_card_id == parent);
  } else {
    CHECK_FALSE(repaired_child->parent_card_id);
  }
  if (preserve_cycle) {
    const auto a = cards.get(cycle_a);
    const auto b = cards.get(cycle_b);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->parent_card_id == cycle_b);
    CHECK(b->parent_card_id == cycle_a);
  }
}

TEST_CASE("ProjectSyncWorker periodically refreshes pull timestamp", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  seed_real_card(remote_dir, "seed-project", "Seed", "hello");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    holder::model::Project project;
    project.project_id = "proj-1";
    project.name = "Project";
    project.root_path = local_dir.string();
    project.git_remote_url = remote_dir.string();
    project.privacy_mode = "plain";
    project.created_at = 1;
    project.updated_at = 1;
    projects.create(project);

    // Seed a recent successful push so push backoff/retry state does not gate pull checks.
    sync.record_push_result(project.project_id, "pushed", true, std::nullopt, now_epoch_seconds());
  }

  holder::platform::Db db;
  db.open(db_path, holder::platform::DbOpen::ExistingOnly);
  const holder::project::ProjectSyncRepo sync(db);
  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(
      db_path,
      {.push_interval_seconds = 2000000000, .pull_interval_seconds = 1, .poll_interval_seconds = 1}
  );
  std::thread thread([&worker, &signals] {
    worker.run(signals);
  });
  const auto stop_and_join = [&signals, &thread] {
    signals.request_stop();
    thread.join();
  };

  // Give startup and the periodic loop time to record two successful pulls.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
  std::optional<long long> first_pull_at;
  std::optional<long long> second_pull_at;
  std::optional<holder::model::ProjectSyncState> state;
  try {
    while (std::chrono::steady_clock::now() < deadline) {
      state = sync.get("proj-1");
      if (state && state->last_pull_at) {
        second_pull_at = state->last_pull_at;
        if (!first_pull_at) first_pull_at = second_pull_at;
        if (*second_pull_at > *first_pull_at) break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  } catch (...) {
    stop_and_join();
    throw;
  }
  stop_and_join();

  INFO("Last sync error: " << (state ? state->last_sync_error.value_or("none") : "no sync state"));
  REQUIRE(first_pull_at.has_value());
  REQUIRE(second_pull_at.has_value());
  REQUIRE(second_pull_at.value() > first_pull_at.value());
}

TEST_CASE("ProjectSyncWorker pull failure uses pull retry lane", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    holder::model::Project project;
    project.project_id = "proj-1";
    project.name = "Project";
    project.root_path = local_dir.string();
    project.git_remote_url = (dir / "missing_remote").string();
    project.privacy_mode = "plain";
    project.created_at = 1;
    project.updated_at = 1;
    projects.create(project);
    sync.record_push_result(project.project_id, "pushed", true, std::nullopt, now_epoch_seconds());
  }

  run_worker_until(db_path, kPullIntervals, sync_state_where(db_path, "proj-1", has_pull_status));
  const auto state = load_sync_state(db_path, "proj-1");
  REQUIRE(state.has_value());
  REQUIRE(state->last_pull_status.has_value());
  REQUIRE(state->last_pull_status.value() == "failed");
  REQUIRE(state->pull_retry_count >= 1);
  REQUIRE(state->next_pull_retry_at.has_value());
}

TEST_CASE(
    "ProjectSyncWorker resolves a diverged pull card-level instead of failing",
    "[sync][worker]"
) {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  // A shared card both sides will edit differently, seeded on what becomes "remote".
  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  const auto remote_seed_db_path = seed_real_card(remote_dir, "proj-1", "Shared", "base");

  // Local starts as a clone of that same history, then diverges: remote gets an edit the local
  // clone never pulled, and the local clone gets its own independent edit to the same card.
  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  {
    // Reuse the seed DB, which already knows this card, to make a real (front-matter-correct)
    // edit via CardStore rather than hand-rolling raw file content.
    auto remote_seed_db = holder::test::open_db_with_schema(remote_seed_db_path);
    holder::index::FtsIndexer fts(remote_seed_db);
    holder::card::CardStore(remote_seed_db, &fts)
        .update_content(kSeedCardId, "remote edit", std::nullopt, 2);
  }

  {
    // Local has no DB row for the card it just pulled (only the file) -- rebuild one first
    // (exactly what a real local peer would already have done on its own pulls), then edit
    // through CardStore the same way.
    auto local_db = holder::test::open_db_with_schema(local_dir.string() + "-seed.db");
    holder::index::FtsIndexer local_fts(local_db);
    holder::project::ProjectRepo local_projects(local_db);
    holder::model::Project local_project;
    local_project.project_id = "proj-1";
    local_project.name = "Project";
    local_project.root_path = local_dir.string();
    local_project.privacy_mode = "plain";
    local_project.created_at = 1;
    local_project.updated_at = 1;
    local_projects.create(local_project);
    holder::store::Rebuilder(local_db, &local_fts).rebuild_project(local_project);
    holder::card::CardStore(local_db, &local_fts)
        .update_content(kSeedCardId, "local edit", std::nullopt, 2);
  }

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(projects, "proj-1", local_dir, remote_dir.string(), "plain");
    sync.record_push_result("proj-1", "pushed", true, std::nullopt, now_epoch_seconds());
  }

  run_worker_until(db_path, kPullIntervals, sync_state_where(db_path, "proj-1", has_pull_status));

  const auto state = load_sync_state(db_path, "proj-1");
  REQUIRE(state.has_value());
  REQUIRE(state->last_pull_status.has_value());
  REQUIRE(state->last_pull_status.value() == "succeeded");

  auto db = holder::test::open_db_with_schema(db_path);
  const auto cards = holder::card::CardRepo(db).list_all("proj-1");
  REQUIRE(cards.size() == 2);
  bool found_conflicted_copy = false;
  for (const auto& card : cards) {
    if (card.title == "Shared (conflicted copy)") found_conflicted_copy = true;
  }
  REQUIRE(found_conflicted_copy);
}

TEST_CASE("ProjectSyncWorker push cycle records successful push", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(projects, "proj-push", local_dir, remote_dir.string(), "plain");
    // Skip startup pull path; this test targets push-cycle push handling.
    sync.record_pull_result("proj-push", "succeeded", true, std::nullopt, now_epoch_seconds());
  }

  run_worker_until(
      db_path,
      kPushIntervals,
      sync_state_where(db_path, "proj-push", has_push_status)
  );
  const auto state = load_sync_state(db_path, "proj-push");
  REQUIRE(state.has_value());
  REQUIRE(state->last_push_status.has_value());
  REQUIRE_FALSE(state->last_push_status.value().empty());
}

TEST_CASE("ProjectSyncWorker push cycle records pull failure", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(
        projects,
        "proj-pull-fail",
        local_dir,
        (dir / "missing_remote").string(),
        "plain"
    );
    // Make startup skip pull, then force run_push_cycle pull attempt.
    sync.record_pull_result(
        "proj-pull-fail",
        "succeeded",
        true,
        std::nullopt,
        now_epoch_seconds() - 10000
    );
  }

  run_worker_until(
      db_path,
      {.push_interval_seconds = 3600, .pull_interval_seconds = 1, .poll_interval_seconds = 1},
      sync_state_where(
          db_path,
          "proj-pull-fail",
          [](const auto& state) {
            return state.last_pull_status != "succeeded";
          }
      )
  );
  const auto state = load_sync_state(db_path, "proj-pull-fail");
  REQUIRE(state.has_value());
  REQUIRE(state->last_pull_status.has_value());
  REQUIRE(state->last_pull_status.value() == "failed");
}

TEST_CASE("ProjectSyncWorker encrypted project push safety failure is recorded", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  // Plaintext card blob should fail encrypted push safety check.
  local_repo.write_file("cards/a.md", "# plain\n");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(projects, "proj-encrypted", local_dir, remote_dir.string(), "encrypted_git");
    sync.record_pull_result("proj-encrypted", "succeeded", true, std::nullopt, now_epoch_seconds());
  }

  run_worker_until(
      db_path,
      kPushIntervals,
      sync_state_where(db_path, "proj-encrypted", has_push_status)
  );
  const auto state = load_sync_state(db_path, "proj-encrypted");
  REQUIRE(state.has_value());
  REQUIRE(state->last_push_status.has_value());
  REQUIRE(state->last_push_status.value() == "unknown_error");
  REQUIRE(state->last_sync_error.has_value());
}

TEST_CASE("ProjectSyncWorker skips project when metrics refresh fails", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto invalid_root = dir / "not_a_repo_dir";
  const auto remote_dir = dir / "remote_repo";
  std::ofstream marker(invalid_root);
  REQUIRE(marker.good());
  marker << "file";
  marker.close();

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-invalid-root", invalid_root, remote_dir.string(), "plain");
  }

  run_worker_with_intervals_for_seconds(db_path, 0, 0, 1, 2);
  const auto state = load_sync_state(db_path, "proj-invalid-root");
  REQUIRE(state.has_value());
  REQUIRE_FALSE(state->last_push_at.has_value());
}

TEST_CASE("ProjectSyncWorker skips project without remote URL", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::model::Project project;
    project.project_id = "proj-no-remote";
    project.name = "Project";
    project.root_path = local_dir.string();
    project.privacy_mode = "plain";
    project.created_at = 1;
    project.updated_at = 1;
    projects.create(project);
  }

  run_worker_with_intervals_for_seconds(db_path, 0, 0, 1, 2);

  const auto state = load_sync_state(db_path, "proj-no-remote");
  REQUIRE_FALSE(state.has_value());
}

TEST_CASE("ProjectSyncWorker run swallows startup and push-cycle exceptions", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  // Point db_path at a directory so sqlite open fails in both startup and push cycle.
  const auto& bad_db_path = dir;

  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(
      bad_db_path,
      {.push_interval_seconds = 0, .pull_interval_seconds = 0, .poll_interval_seconds = 1}
  );
  std::exception_ptr thread_error;
  std::thread thread([&worker, &signals, &thread_error]() {
    try {
      worker.run(signals);
    } catch (...) {
      thread_error = std::current_exception();
    }
  });

  std::this_thread::sleep_for(std::chrono::seconds(2));
  std::raise(SIGTERM);
  thread.join();

  REQUIRE(thread_error == nullptr);
}

TEST_CASE(
    "ProjectSyncWorker startup handles pull and metrics failures on corrupted repo",
    "[sync][worker]"
) {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "seed\n");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "local\n");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  {
    std::ofstream head(local_dir / ".git" / "HEAD");
    REQUIRE(head.good());
    head << "definitely-not-a-valid-head-ref\n";
  }

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-startup-postpull", local_dir, remote_dir.string(), "plain");
  }

  run_worker_startup(db_path);

  const auto state = load_sync_state(db_path, "proj-startup-postpull");
  REQUIRE(state.has_value());
  REQUIRE(state->last_pull_status.has_value());
  REQUIRE(state->last_pull_status.value() == "failed");
}

TEST_CASE("ProjectSyncWorker catches post-pull metrics refresh failure", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(
        projects,
        "proj-post-pull-metrics-fail",
        local_dir,
        (dir / "missing_remote").string(),
        "plain"
    );
    // Force pull attempt in push cycle.
    sync.record_pull_result(
        "proj-post-pull-metrics-fail",
        "succeeded",
        true,
        std::nullopt,
        now_epoch_seconds() - 10000
    );
  }

  SyncWorkerHookGuard guard;
  holder::sync::ProjectSyncWorker::set_fail_post_pull_metrics_for_tests(true);
  run_worker_with_intervals_for_seconds(db_path, 3600, 1, 1, 2);

  const auto state = load_sync_state(db_path, "proj-post-pull-metrics-fail");
  REQUIRE(state.has_value());
  REQUIRE(state->last_pull_status.has_value());
}

TEST_CASE("ProjectSyncWorker catches post-push metrics refresh failure", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote_repo";
  const auto local_dir = dir / "local_repo";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");

  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(
        projects,
        "proj-post-push-metrics-fail",
        local_dir,
        remote_dir.string(),
        "plain"
    );
    // Skip pull path; focus on push path.
    sync.record_pull_result(
        "proj-post-push-metrics-fail",
        "succeeded",
        true,
        std::nullopt,
        now_epoch_seconds()
    );
  }

  SyncWorkerHookGuard guard;
  holder::sync::ProjectSyncWorker::set_fail_post_push_metrics_for_tests(true);
  run_worker_until(
      db_path,
      kPushIntervals,
      sync_state_where(db_path, "proj-post-push-metrics-fail", has_push_status)
  );

  const auto state = load_sync_state(db_path, "proj-post-push-metrics-fail");
  REQUIRE(state.has_value());
  REQUIRE(state->last_push_status.has_value());
}

namespace {

// A project whose local repository has one commit, with a bare remote that accepts pushes.
struct FinalPushFixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  std::filesystem::path db_path = dir / "holder.db";
  std::filesystem::path remote_dir = dir / "remote.git";
  std::filesystem::path local_dir = dir / "local_repo";

  FinalPushFixture() {
    holder::test::init_bare_repo(remote_dir);
    holder::git::GitRepo local_repo;
    local_repo.open_or_init(local_dir);
    local_repo.write_file("cards/a.md", "hello");
    local_repo.stage_path("cards/a.md");
    local_repo.commit("seed");

    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-final", local_dir, remote_dir.string(), "plain");
  }

  // Pretend a push just succeeded, so a normal cycle would wait out the whole push interval.
  void record_recent_push() {
    holder::platform::Db db;
    db.open(db_path);
    holder::project::ProjectSyncRepo sync(db);
    sync.record_push_result("proj-final", "pushed", true, std::nullopt, now_epoch_seconds());
  }
};

holder::sync::ProjectSyncWorker worker_with_long_push_interval(const std::filesystem::path& db_path
) {
  return holder::sync::ProjectSyncWorker(
      db_path,
      {.push_interval_seconds = 2000000000,
       .pull_interval_seconds = 3600,
       .poll_interval_seconds = 1}
  );
}

} // namespace

TEST_CASE(
    "a final push sends unpushed commits even though the push interval has not passed",
    "[sync][worker][final-push]"
) {
  FinalPushFixture fixture;
  fixture.record_recent_push();
  REQUIRE_FALSE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));

  auto worker = worker_with_long_push_interval(fixture.db_path);
  REQUIRE(worker.run_final_push() == 1);

  REQUIRE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
  const auto state = load_sync_state(fixture.db_path, "proj-final");
  REQUIRE(state.has_value());
  REQUIRE(state->last_push_status == std::optional<std::string>("pushed"));
  REQUIRE(state->unpushed_commits_count == 0);
}

TEST_CASE("A sync ended by closing Holder isn't a failure to wait after", "[sync][worker]") {
  struct Closing final : holder::git::RemoteGit {
    std::optional<std::string> fetch(const holder::git::RemoteTransfer&) override {
      throw holder::git::TransferStoppedError();
    }
    holder::git::PushResult push(const holder::git::RemoteTransfer&, const std::string&) override {
      throw holder::git::TransferStoppedError();
    }
    std::vector<std::string> list(const holder::git::RemoteTransfer&, const std::string&) override {
      throw holder::git::TransferStoppedError();
    }
    holder::git::RemoteProbeResult probe(const std::string&, const holder::git::RemoteAccess&)
        override {
      return {};
    }
  };
  FinalPushFixture fixture;
  {
    const holder::git::RemoteGitScope closing(std::make_shared<Closing>());
    worker_with_long_push_interval(fixture.db_path).run_final_push();
    holder::platform::Db db;
    db.open(fixture.db_path);
    holder::git::RealGitOps git;
    const auto result = holder::sync::run_project_sync(
        db,
        nullptr,
        git,
        "proj-final",
        {.pull = true, .push = true, .push_after_failed_pull = true, .now = now_epoch_seconds()}
    );
    CHECK(result.pull.status == holder::sync::PullPhaseStatus::Failed);
    CHECK_FALSE(result.push.attempted);
  }
  const auto state = load_sync_state(fixture.db_path, "proj-final");
  REQUIRE(state);
  CHECK_FALSE(state->last_sync_error);
  CHECK_FALSE(state->next_retry_at);
  CHECK_FALSE(state->next_pull_retry_at);

  // The next Holder sends it straight away.
  CHECK(worker_with_long_push_interval(fixture.db_path).run_final_push() == 1);
  CHECK(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
}

TEST_CASE("Changes are sent soon after they're made", "[sync][worker]") {
  FinalPushFixture fixture;
  REQUIRE(worker_with_long_push_interval(fixture.db_path).run_final_push() == 1);
  {
    holder::platform::Db db;
    db.open(fixture.db_path);
    holder::project::ProjectSyncRepo(db)
        .record_pull_result("proj-final", "succeeded", true, std::nullopt, now_epoch_seconds());
  }
  holder::git::GitRepo local;
  local.open_or_init(fixture.local_dir);
  local.write_file("cards/a.md", "hello again");
  local.stage_path("cards/a.md");
  local.commit("another");
  REQUIRE_FALSE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));

  run_worker_until(
      fixture.db_path,
      {.push_interval_seconds = 2000000000,
       .pull_interval_seconds = 3600,
       .poll_interval_seconds = 1,
       .changes_push_interval_seconds = 1},
      [&] {
        return holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir);
      }
  );
  CHECK(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
}

TEST_CASE("Changes and the project in use don't wait for the next round", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote.git";
  const auto local_dir = dir / "local";
  holder::test::init_bare_repo(remote_dir);
  holder::git::GitRepo local;
  local.open_or_init(local_dir);
  seed_real_card(local_dir, "proj-used", "Seed", "hello");
  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-used", local_dir, remote_dir.string(), "plain");
    holder::project::ProjectSyncRepo(db)
        .record_pull_result("proj-used", "succeeded", true, std::nullopt, now_epoch_seconds());
  }
  REQUIRE(worker_with_long_push_interval(db_path).run_final_push() == 1);
  auto before = load_sync_state(db_path, "proj-used")->last_pull_at;
  // The next round is an hour away, and so is a regular push.
  holder::sync::ProjectSyncWorkerIntervals intervals{
      .push_interval_seconds = 2000000000,
      .pull_interval_seconds = 3600,
      .poll_interval_seconds = 3600,
      .changes_push_interval_seconds = 3600,
      .shown_pull_interval_seconds = 1,
      .quiet_seconds = 1
  };
  const auto run_until = [&](const std::string& shown,
                             const std::function<bool()>& act,
                             const std::function<bool()>& done) {
    std::atomic<bool> acted{false};
    holder::core::SignalHandler signals;
    holder::sync::ProjectSyncWorker worker(db_path, intervals, {}, {}, {}, [&, shown] {
      return shown != "another, then proj-used" ? shown : acted ? "proj-used" : "another";
    });
    std::thread thread([&] {
      worker.run(signals);
    });
    std::this_thread::sleep_for(std::chrono::seconds(3));
    acted = act();
    bool is_done = false;
    for (int i = 0; i < 200 && !is_done; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      is_done = done();
    }
    signals.request_stop();
    thread.join();
    return acted && is_done;
  };
  const auto pulled = [&] {
    return load_sync_state(db_path, "proj-used")->last_pull_at != before;
  };
  SECTION("a change is sent once there are no more") {
    CHECK(run_until(
        "",
        [&] {
          local.write_file("notes.txt", "hello again");
          local.stage_path("notes.txt");
          local.commit("another");
          return !holder::test::remote_has_local_head(local_dir, remote_dir);
        },
        [&] {
          return holder::test::remote_has_local_head(local_dir, remote_dir);
        }
    ));
  }
  SECTION("the project in use is pulled") {
    CHECK(run_until(
        "proj-used",
        [] {
          return true;
        },
        pulled
    ));
  }
  SECTION("one just opened is pulled at once") {
    {
      holder::platform::Db db;
      db.open(db_path);
      holder::project::ProjectSyncRepo(db).record_pull_result(
          "proj-used",
          "succeeded",
          true,
          std::nullopt,
          now_epoch_seconds() - 600
      );
    }
    before = load_sync_state(db_path, "proj-used")->last_pull_at;
    intervals.shown_pull_interval_seconds = 300;
    CHECK(run_until(
        "another, then proj-used",
        [&] {
          return !pulled();
        },
        pulled
    ));
  }
  SECTION("another isn't") {
    CHECK(run_until(
        "another",
        [&] {
          return !pulled();
        },
        [] {
          return true;
        }
    ));
  }
}

TEST_CASE("Somebody else's changes are fetched before ours are sent", "[sync][worker]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote.git";
  const auto alice_dir = dir / "alice";
  const auto bob_dir = dir / "bob";
  holder::test::init_bare_repo(remote_dir);

  holder::git::GitRepo bob;
  bob.open_or_init(bob_dir);
  seed_real_card(bob_dir, "proj-two", "Seed", "hello");
  bob.set_remote("origin", remote_dir.string());
  const auto bob_sends = [&] {
    REQUIRE(bob.push_branch("origin", "", true).status == holder::git::PushStatus::Pushed);
  };
  bob_sends();
  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-two", alice_dir, remote_dir.string(), "plain");
  }
  const auto state = [&] {
    return load_sync_state(db_path, "proj-two");
  };
  run_worker_until(db_path, kPullIntervals, [&] {
    return state() && state()->last_pull_at;
  });
  REQUIRE(state()->last_pull_at);

  // Both change something, and Bob's goes first. The next regular pull is an hour away.
  bob.write_file("bob.txt", "crisps");
  bob.stage_path("bob.txt");
  bob.commit("Bob's");
  bob_sends();
  holder::git::GitRepo alice;
  alice.open_or_init(alice_dir);
  alice.write_file("alice.txt", "cake");
  alice.stage_path("alice.txt");
  alice.commit("Alice's");
  {
    holder::platform::Db db;
    db.open(db_path);
    holder::project::ProjectSyncRepo(db)
        .record_pull_result("proj-two", "succeeded", true, std::nullopt, now_epoch_seconds());
  }
  // A refused push would wait a minute before the next try, longer than this runs.
  run_worker_until(
      db_path,
      {.push_interval_seconds = 2000000000,
       .pull_interval_seconds = 3600,
       .poll_interval_seconds = 1,
       .changes_push_interval_seconds = 1},
      [&] {
        return holder::test::remote_has_local_head(alice_dir, remote_dir);
      }
  );
  CHECK(holder::test::remote_has_local_head(alice_dir, remote_dir));
  CHECK(std::filesystem::exists(alice_dir / "bob.txt"));
  CHECK_FALSE(state()->last_sync_error);
}

TEST_CASE("Projects are pulled more often while an app is open", "[sync][worker]") {
  FinalPushFixture fixture;
  REQUIRE(worker_with_long_push_interval(fixture.db_path).run_final_push() == 1);
  const auto pulled_at = now_epoch_seconds() - 60;
  {
    holder::platform::Db db;
    db.open(fixture.db_path);
    holder::project::ProjectSyncRepo(db)
        .record_pull_result("proj-final", "succeeded", true, std::nullopt, pulled_at);
  }
  const auto pulls = [&](bool somebody_here) {
    holder::core::SignalHandler signals;
    holder::sync::ProjectSyncWorker worker(
        fixture.db_path,
        {.push_interval_seconds = 2000000000,
         .pull_interval_seconds = 3600,
         .poll_interval_seconds = 1},
        {},
        [somebody_here] {
          return somebody_here;
        }
    );
    std::thread thread([&] {
      worker.run(signals);
    });
    bool pulled = false;
    for (int i = 0; i < (somebody_here ? 200 : 20) && !pulled; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      const auto state = load_sync_state(fixture.db_path, "proj-final");
      // The fixture's file isn't a card, so what counts is that a pull was tried.
      pulled = state && (state->last_pull_at != pulled_at || state->next_pull_retry_at);
    }
    signals.request_stop();
    thread.join();
    return pulled;
  };
  CHECK_FALSE(pulls(false));
  CHECK(pulls(true));
}

TEST_CASE(
    "a final push has nothing to do once everything is pushed",
    "[sync][worker][final-push]"
) {
  FinalPushFixture fixture;
  fixture.record_recent_push();
  auto worker = worker_with_long_push_interval(fixture.db_path);

  REQUIRE(worker.run_final_push() == 1);
  REQUIRE(worker.run_final_push() == 0);
  REQUIRE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
}

TEST_CASE(
    "a final push picks up a commit made after the previous push",
    "[sync][worker][final-push]"
) {
  FinalPushFixture fixture;
  fixture.record_recent_push();
  auto worker = worker_with_long_push_interval(fixture.db_path);
  REQUIRE(worker.run_final_push() == 1);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(fixture.local_dir);
  local_repo.write_file("cards/b.md", "written later");
  local_repo.stage_path("cards/b.md");
  local_repo.commit("later");
  REQUIRE_FALSE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));

  REQUIRE(worker.run_final_push() == 1);
  REQUIRE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
}

TEST_CASE("a final push respects the back-off after a failed push", "[sync][worker][final-push]") {
  FinalPushFixture fixture;
  {
    holder::platform::Db db;
    db.open(fixture.db_path);
    holder::project::ProjectSyncRepo sync(db);
    sync.record_push_result(
        "proj-final",
        "network_error",
        false,
        std::string("offline"),
        now_epoch_seconds()
    );
  }
  const auto before = load_sync_state(fixture.db_path, "proj-final");
  REQUIRE(before.has_value());
  REQUIRE(before->next_retry_at.has_value());
  REQUIRE(before->next_retry_at.value() > now_epoch_seconds());

  auto worker = worker_with_long_push_interval(fixture.db_path);
  REQUIRE(worker.run_final_push() == 0);
  REQUIRE_FALSE(holder::test::remote_has_local_head(fixture.local_dir, fixture.remote_dir));
}

TEST_CASE("a final push skips a project without a remote", "[sync][worker][final-push]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto local_dir = dir / "local_repo";
  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    create_project(projects, "proj-local", local_dir, "", "plain");
  }

  auto worker = worker_with_long_push_interval(db_path);
  REQUIRE(worker.run_final_push() == 0);
}

TEST_CASE("an idle sync worker polling does not count as activity", "[sync][worker][activity]") {
  // Every poll wakes the worker, but with nothing due it does no work, and a daemon started with
  // --idle-exit must still be able to go quiet. Otherwise an idle period longer than the poll
  // interval could never be reached.
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote.git";
  const auto local_dir = dir / "local_repo";
  holder::test::init_bare_repo(remote_dir);
  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(projects, "proj-quiet", local_dir, remote_dir.string(), "plain");
    // A pull and a push have just happened, so neither is due for a long time.
    sync.record_pull_result("proj-quiet", "succeeded", true, std::nullopt, now_epoch_seconds());
    sync.record_push_result("proj-quiet", "pushed", true, std::nullopt, now_epoch_seconds());
  }

  holder::core::activity().touch();
  run_worker_with_intervals_for_seconds(db_path, 2000000000, 2000000000, 1, 4);

  // The worker woke several times in those four seconds, and none of them was activity.
  REQUIRE(holder::core::activity().quiet_for() >= std::chrono::seconds(3));
  REQUIRE(holder::core::activity().active() == 0);
}

TEST_CASE("sync work that is due does count as activity", "[sync][worker][activity]") {
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  const auto remote_dir = dir / "remote.git";
  const auto local_dir = dir / "local_repo";
  holder::test::init_bare_repo(remote_dir);
  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  {
    auto db = holder::test::open_db_with_schema(db_path);
    holder::project::ProjectRepo projects(db);
    holder::project::ProjectSyncRepo sync(db);
    create_project(projects, "proj-busy", local_dir, remote_dir.string(), "plain");
    sync.record_pull_result("proj-busy", "succeeded", true, std::nullopt, now_epoch_seconds());
    // No push has happened yet, so the first cycle pushes.
  }

  holder::platform::Db db;
  db.open(db_path, holder::platform::DbOpen::ExistingOnly);
  const holder::project::ProjectSyncRepo sync(db);
  holder::core::SignalHandler signals;
  holder::sync::ProjectSyncWorker worker(
      db_path,
      {.push_interval_seconds = 2000000000,
       .pull_interval_seconds = 2000000000,
       .poll_interval_seconds = 1}
  );
  auto& activity = holder::core::activity();
  using Clock = holder::core::ActivityTracker::Clock;
  activity.touch();
  const auto started = Clock::now();
  std::thread thread([&worker, &signals] {
    worker.run(signals);
  });
  const auto stop_and_join = [&signals, &thread] {
    signals.request_stop();
    thread.join();
  };

  // Startup can take longer than a poll interval. Wait for a recorded push before stopping.
  const auto deadline = started + std::chrono::seconds(20);
  std::optional<holder::model::ProjectSyncState> state;
  try {
    state = sync.get("proj-busy");
    while ((!state || !state->last_push_status) && Clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      state = sync.get("proj-busy");
    }
  } catch (...) {
    stop_and_join();
    throw;
  }
  stop_and_join();

  REQUIRE(state);
  REQUIRE(state->last_push_status == std::optional<std::string>("pushed"));
  const auto elapsed = Clock::now() - started;
  REQUIRE(activity.quiet_for() < elapsed);
  REQUIRE(activity.active() == 0);
}

TEST_CASE(
    "A failed final push leaves commits local for a later run",
    "[sync][worker][final-push]"
) {
  FinalPushFixture fixture;
  const auto unavailable = fixture.dir / "offline.git";
  std::filesystem::rename(fixture.remote_dir, unavailable);
  holder::git::GitRepo local;
  local.open_or_init(fixture.local_dir);
  const auto original_head = local.head_oid();
  REQUIRE(original_head);

  auto worker = worker_with_long_push_interval(fixture.db_path);
  REQUIRE(worker.run_final_push() == 1);
  const auto state = load_sync_state(fixture.db_path, "proj-final");
  REQUIRE(state);
  REQUIRE(state->last_push_status);
  CHECK(*state->last_push_status != "pushed");
  CHECK(local.head_oid() == original_head);
  CHECK(state->next_retry_at.has_value());
  CHECK_FALSE(holder::test::remote_has_local_head(fixture.local_dir, unavailable));
}

TEST_CASE("ProjectSyncWorker never creates a missing database", "[sync][worker]") {
  // The daemon's own connection may still be using a database that was moved or deleted. A new
  // empty file at the path would sit beside that database's WAL and shared-memory files, and the
  // health monitor would see a healthy database and keep the daemon running.
  const auto dir = holder::test::make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::sync::ProjectSyncWorker worker(db_path);
  CHECK_THROWS(worker.run_final_push());
  run_worker_for_seconds(db_path, 1);
  CHECK_FALSE(std::filesystem::exists(db_path));
}
