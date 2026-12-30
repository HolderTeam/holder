#include "ai/AiMessagePaths.h"
#include "ai/AiMessageRepo.h"
#include "ai/AiNudgeDurability.h"
#include "ai/AiNudgeRepo.h"
#include "ai/AiThreadDurability.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "ai/AiThreadStateDurability.h"
#include "api/AiThreadWrite.h"
#include "app/Bootstrap.h"
#include "git/GitRepo.h"
#include "http_test_helpers.h"
#include "index/FtsIndexer.h"
#include "model/GitLockedError.h"
#include "platform/Fs.h"
#include "platform/ProjectFileRemoval.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "project/Rebuilder.h"
#include <catch2/matchers/catch_matchers_string.hpp>
#include <sqlite3.h>

namespace {
void check_no_busy_statements(holder::platform::Db& db) {
  // FTS retains idle internal prepared statements. An interrupted application
  // query must not retain an active statement or its read transaction.
  for (auto* statement = sqlite3_next_stmt(db.handle(), nullptr); statement;
       statement = sqlite3_next_stmt(db.handle(), statement)) {
    INFO(sqlite3_sql(statement));
    CHECK_FALSE(sqlite3_stmt_busy(statement));
  }
}

struct DurabilityFixture {
  std::filesystem::path root = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(root / "holder.db");
  holder::model::Project project;
  explicit DurabilityFixture(bool encrypted = false) {
    holder::model::Project input;
    input.project_id = "project";
    input.name = "Durability";
    input.privacy_mode = encrypted ? "encrypted_git" : "plain";
    input.created_at = input.updated_at = 10;
    project = holder::project::ProjectStore(db).create(
        input,
        [] {
          return "unused";
        },
        root / "projects"
    );
    holder::model::AiThread thread;
    thread.thread_id = "thread-one";
    thread.project_id = project.project_id;
    thread.title = "Conversation";
    thread.created_at = thread.updated_at = 11;
    holder::ai::AiThreadRepo(db).create(thread);
  }
  std::filesystem::path state_path() const {
    return std::filesystem::path(project.root_path) / "ai_thread_state/th/re/thread-one.json";
  }
};
} // namespace

TEST_CASE("AI thread creation rejects an invalid ID before inserting a row", "[durability]") {
  DurabilityFixture f;
  holder::api::AiThreadCreateRequest request;
  request.project_id = f.project.project_id;
  request.title = "New conversation";
  request.thread_id = std::optional<std::string>{"invalid:name"};
  REQUIRE_THROWS_AS(
      holder::api::post_ai_threads(
          f.db,
          [] {
            return "generated-id";
          },
          request
      ),
      std::invalid_argument
  );
  CHECK_FALSE(holder::ai::AiThreadRepo(f.db).get("invalid:name"));
}

TEST_CASE("AI thread creation can retry after clearing an obstructed manifest", "[durability]") {
  namespace fs = std::filesystem;
  DurabilityFixture f;
  holder::ai::AiThreadRepo threads(f.db);
  holder::api::AiThreadCreateRequest request;
  request.project_id = f.project.project_id;
  request.title = "New conversation";
  request.thread_id = std::optional<std::string>{"thread-two"};
  const auto manifest = fs::path(f.project.root_path) / "ai_threads/th/re/thread-two.json";
  const auto create = [&] {
    holder::api::post_ai_threads(
        f.db,
        [] {
          return "unused";
        },
        request
    );
  };

  auto obstruction = manifest;
  SECTION("directory at the manifest path") {
    fs::create_directories(obstruction);
    REQUIRE_THROWS_WITH(create(), Catch::Matchers::ContainsSubstring("not a regular file"));
    CHECK(fs::is_directory(obstruction));
  }
  SECTION("regular file at the immediate parent shard") {
    obstruction = manifest.parent_path();
    fs::create_directories(obstruction.parent_path());
    std::ofstream(obstruction) << "Keep this file";
    REQUIRE_THROWS_WITH(create(), Catch::Matchers::ContainsSubstring("not a directory"));
    CHECK(holder::core::RealFs{}.read_file(obstruction) == "Keep this file");
  }
  SECTION("regular file at an earlier shard") {
    obstruction = manifest.parent_path().parent_path();
    fs::create_directories(obstruction.parent_path());
    std::ofstream(obstruction) << "Keep this file";
    REQUIRE_THROWS_WITH(create(), Catch::Matchers::ContainsSubstring("not a directory"));
    CHECK(holder::core::RealFs{}.read_file(obstruction) == "Keep this file");
  }
  CHECK_FALSE(threads.get("thread-two"));
  REQUIRE(fs::remove(obstruction));

  REQUIRE_NOTHROW(create());
  CHECK(threads.get("thread-two").has_value());
  CHECK(fs::is_regular_file(manifest));
}

TEST_CASE("AI thread deletion respects the project root and managed paths", "[durability]") {
  namespace fs = std::filesystem;
  DurabilityFixture f;
  holder::ai::AiThreadRepo threads(f.db);
  const auto thread = threads.get("thread-one");
  REQUIRE(thread);
  holder::ai::persist_ai_thread(f.db, *thread);
  const fs::path root = f.project.root_path;
  const auto contents = root / "ai_threads";
  const auto manifest = contents / "th/re/thread-one.json";
  REQUIRE(fs::is_regular_file(manifest));

  SECTION("an owner can use a symlink as the project root") {
    const auto alias = f.root / "project-alias";
    std::error_code error;
    fs::create_directory_symlink(root, alias, error);
    if (error) SKIP("Directory symlinks unavailable: " + error.message());
    holder::project::ProjectRepo(f.db).update_root_path(f.project.project_id, alias.string(), 12);

    holder::api::delete_ai_threads_thread_id(f.db, thread->thread_id);
    CHECK_FALSE(fs::exists(manifest));
    CHECK_FALSE(threads.get(thread->thread_id));
  }

  SECTION("a link inside the project is rejected before deleting") {
    const auto moved = root / "saved-thread-files";
    fs::rename(contents, moved);
    std::error_code error;
    fs::create_directory_symlink(moved, contents, error);
    if (error) SKIP("Directory symlinks unavailable: " + error.message());

    CHECK_THROWS(holder::api::delete_ai_threads_thread_id(f.db, thread->thread_id));
    CHECK(fs::is_regular_file(moved / "th/re/thread-one.json"));
    CHECK(threads.get(thread->thread_id).has_value());
  }

  SECTION("a directory in place of a manifest is preserved") {
    fs::rename(manifest, manifest.parent_path() / "saved-thread.json");
    fs::create_directory(manifest);

    CHECK_THROWS(holder::api::delete_ai_threads_thread_id(f.db, thread->thread_id));
    CHECK(fs::is_directory(manifest));
    CHECK(threads.get(thread->thread_id).has_value());
  }

  SECTION("Git must name the same working directory") {
    const auto other = f.root / "other-checkout";
    const auto other_file = other / "ai_threads/th/re/thread-one.json";
    fs::create_directories(other_file.parent_path());
    std::ofstream(other_file) << "Other checkout";
    const auto config = root / ".git/config";
    std::ofstream(config, std::ios::app)
        << "\n[core]\n\tworktree = " << other.generic_string() << "\n\tsymlinks = true\n";
    const holder::core::RealFs files;
    const auto config_before = files.read_file(config);
    const auto index_before = files.read_file(root / ".git/index");
    const auto manifest_before = files.read_file(manifest);
    holder::git::GitRepo history;
    history.open_existing_without_config_changes(root);
    const auto workdir = history.working_directory();
    REQUIRE(workdir);
    REQUIRE(fs::equivalent(*workdir, other));
    const auto head = history.head_oid();

    REQUIRE_THROWS_WITH(
        holder::api::delete_ai_threads_thread_id(f.db, thread->thread_id),
        Catch::Matchers::ContainsSubstring("does not match")
    );
    CHECK(threads.get(thread->thread_id).has_value());
    CHECK(files.read_file(manifest) == manifest_before);
    CHECK(files.read_file(other_file) == "Other checkout");
    CHECK(files.read_file(config) == config_before);
    CHECK(files.read_file(root / ".git/index") == index_before);
    history.open_existing_without_config_changes(root);
    CHECK(history.head_oid() == head);
  }
}

TEST_CASE("Deleting an AI thread takes all its files and history entries with it", "[durability]") {
  namespace fs = std::filesystem;
  DurabilityFixture f;
  holder::index::FtsIndexer fts(f.db);
  holder::ai::AiMessageRepo messages(f.db, &fts);
  const auto thread = holder::ai::AiThreadRepo(f.db).get("thread-one");
  REQUIRE(thread);
  holder::ai::persist_ai_thread(f.db, *thread);
  REQUIRE(holder::ai::persist_thread_compaction_state(f.db, {"thread-one", {}, {}, {}, 13}));
  holder::model::AiMessage message;
  message.thread_id = "thread-one";
  message.role = "user";
  message.source = "manual";
  message.content = "findable";
  message.created_at = 12;
  for (const auto* id : {"message-live", "message-trash"}) {
    message.message_id = id;
    messages.append(message);
  }
  messages.trash("message-trash", 20);
  const fs::path root = f.project.root_path;
  const std::vector<fs::path> files{
      root / holder::ai::ai_thread_manifest_rel_path("thread-one"),
      root / holder::core::ai_message_rel_path("message-live"),
      root / holder::core::ai_message_trash_rel_path("message-trash"),
      f.state_path(),
  };
  for (const auto& file : files)
    REQUIRE(fs::is_regular_file(file));

  holder::api::delete_ai_threads_thread_id(f.db, "thread-one");

  for (const auto& file : files)
    CHECK_FALSE(fs::exists(file));
  CHECK_FALSE(messages.get("message-live"));
  // Nothing is left for a rebuild to trip over.
  const auto stats = holder::store::Rebuilder(f.db, nullptr).rebuild_project(f.project);
  CHECK(stats.ai_threads == 0);
  CHECK(stats.ai_messages == 0);
}

TEST_CASE("Deleting an AI thread is committed even after Git refused it", "[durability]") {
  namespace fs = std::filesystem;
  DurabilityFixture f;
  const auto thread = holder::ai::AiThreadRepo(f.db).get("thread-one");
  REQUIRE(thread);
  holder::ai::persist_ai_thread(f.db, *thread);
  const fs::path root = f.project.root_path;
  const auto relative = holder::ai::ai_thread_manifest_rel_path("thread-one");
  const auto committed = [&] {
    holder::git::GitRepo git;
    git.open_existing_without_config_changes(root);
    return git.read_blob_at(git.head_oid().value(), relative).has_value();
  };
  REQUIRE(committed());

  SECTION("a locked project keeps its files") {
    const auto lock = root / ".git/index.lock";
    std::ofstream(lock) << "busy";
    CHECK_THROWS_AS(
        holder::api::delete_ai_threads_thread_id(f.db, "thread-one"),
        holder::model::GitLockedError
    );
    CHECK(fs::is_regular_file(root / relative));
    CHECK(holder::ai::AiThreadRepo(f.db).get("thread-one").has_value());
    fs::remove(lock);
  }
  SECTION("an earlier attempt removed the files but not from Git") {
    REQUIRE(fs::remove(root / relative));
  }

  holder::api::delete_ai_threads_thread_id(f.db, "thread-one");
  CHECK_FALSE(fs::exists(root / relative));
  CHECK_FALSE(holder::ai::AiThreadRepo(f.db).get("thread-one"));
  CHECK_FALSE(committed());
}

TEST_CASE("The saved state of a deleted AI thread does not stop a rebuild", "[durability]") {
  DurabilityFixture f;
  REQUIRE(holder::ai::persist_thread_compaction_state(f.db, {"thread-one", {}, {}, {}, 13}));
  f.db.exec("DELETE FROM ai_threads");
  CHECK(holder::ai::restore_thread_compaction_states(f.db, f.project) == 0);
}

TEST_CASE("Managed file removal stays with the directory it opened", "[durability]") {
  namespace fs = std::filesystem;
  const auto root = holder::test::make_temp_dir();
  const auto relative = fs::path("managed/shard/document.json");
  const auto original = root / relative;
  const auto moved = root / "moved-shard";
  fs::create_directories(original.parent_path());
  std::ofstream(original) << "Original";

  holder::platform::ProjectFileRemoval pending(root, relative);
  REQUIRE(pending.found());
  std::error_code rename_error;
  fs::rename(original.parent_path(), moved, rename_error);
#ifdef _WIN32
  // Open Windows directory handles deny delete sharing during removal.
  REQUIRE(rename_error);
  CHECK(pending.remove());
  CHECK_FALSE(fs::exists(original));
#else
  REQUIRE_FALSE(rename_error);
  fs::create_directory(original.parent_path());
  std::ofstream(original) << "Replacement";
  CHECK(pending.remove());
  CHECK_FALSE(fs::exists(moved / original.filename()));
  CHECK(holder::core::RealFs{}.read_file(original) == "Replacement");
#endif
}

TEST_CASE("AI durable state backfills and restores optional fields", "[durability]") {
  bool encrypted = false;
  SECTION("plain") {}
  SECTION("encrypted") { encrypted = true; }
  DurabilityFixture f(encrypted);
  f.db.exec(
      "INSERT INTO ai_thread_compaction_state VALUES('thread-one','summary','[]','message-last',12)"
  );
  CHECK_FALSE(holder::ai::all_thread_compaction_states_are_durable(f.db));
  CHECK(holder::ai::backfill_thread_compaction_states(f.db) == 1);
  CHECK(holder::ai::all_thread_compaction_states_are_durable(f.db));
  CHECK(holder::ai::backfill_thread_compaction_states(f.db) == 0);
  f.db.exec("DELETE FROM ai_thread_compaction_state");
  std::ofstream(f.state_path().parent_path() / "._thread-one.json") << "left by macOS";
  CHECK(holder::ai::restore_thread_compaction_states(f.db, f.project) == 1);
  const auto restored = holder::api::support::load_thread_compaction_state(f.db, "thread-one");
  REQUIRE(restored.has_value());
  CHECK(restored->rolling_summary == "summary");
  CHECK(restored->pinned_facts_json == "[]");
  CHECK(restored->last_compacted_message_id == "message-last");
  CHECK(restored->updated_at == 12);
  CHECK(holder::ai::persist_thread_compaction_state(f.db, {"thread-one", {}, {}, {}, 13}));
  CHECK(holder::ai::restore_thread_compaction_states(f.db, f.project) == 1);
  const auto cleared = holder::api::support::load_thread_compaction_state(f.db, "thread-one");
  REQUIRE(cleared.has_value());
  CHECK_FALSE(cleared->rolling_summary.has_value());
  CHECK_FALSE(cleared->pinned_facts_json.has_value());
  CHECK_FALSE(cleared->last_compacted_message_id.has_value());
}

TEST_CASE(
    "AI durable state rejects corrupt files and releases failed SQL statements",
    "[durability]"
) {
  DurabilityFixture f;
  auto state = nlohmann::json{{"version", 1}, {"thread_id", "thread-one"}, {"updated_at", 12}};
  std::string expected;
  SECTION("unsupported version") {
    state["version"] = 2;
    expected = "unsupported";
  }
  SECTION("empty thread id") {
    state["thread_id"] = "";
    expected = "no thread_id";
  }
  SECTION("mismatched filename") {
    state["thread_id"] = "thread-two";
    expected = "does not match";
  }
  SECTION("prepare failure") {
    f.db.exec("DROP TABLE ai_thread_compaction_state");
    expected = "prepare";
  }
  SECTION("write failure") {
    f.db.exec(
        "CREATE TRIGGER reject_state BEFORE INSERT ON ai_thread_compaction_state BEGIN SELECT RAISE(ABORT, 'test'); END"
    );
    expected = "restore AI thread state failed";
  }
  std::filesystem::create_directories(f.state_path().parent_path());
  std::ofstream(f.state_path()) << state.dump();
  REQUIRE_THROWS_WITH(
      holder::ai::restore_thread_compaction_states(f.db, f.project),
      Catch::Matchers::ContainsSubstring(expected)
  );
  check_no_busy_statements(f.db);
}

TEST_CASE("AI durability backfill failures release their active statements", "[durability]") {
  DurabilityFixture f;
  bool nudge = false;
  SECTION("thread state backfill") {}
  SECTION("nudge dismissal backfill") { nudge = true; }
  if (nudge) {
    f.db.exec(
        "INSERT INTO ai_nudges(nudge_id,kind,project_id,title,body,meta_json,created_at,dismissed_at) VALUES('x','test','project','Title','Body','{}',1,2)"
    );
    REQUIRE_THROWS(holder::ai::backfill_nudge_dismissals(f.db));
    check_no_busy_statements(f.db);
    REQUIRE_THROWS(holder::ai::all_nudge_dismissals_are_durable(f.db));
  } else {
    f.db.exec("UPDATE ai_threads SET thread_id='x'");
    f.db.exec("INSERT INTO ai_thread_compaction_state VALUES('x',NULL,NULL,NULL,12)");
    REQUIRE_THROWS(holder::ai::backfill_thread_compaction_states(f.db));
    check_no_busy_statements(f.db);
    REQUIRE_THROWS(holder::ai::all_thread_compaction_states_are_durable(f.db));
  }
  check_no_busy_statements(f.db);
}

TEST_CASE("AI nudge dismissals backfill and restore encrypted and plain metadata", "[durability]") {
  bool encrypted = false;
  SECTION("plain") {}
  SECTION("encrypted") { encrypted = true; }
  DurabilityFixture f(encrypted);
  f.db.exec(
      "INSERT INTO ai_nudges(nudge_id,kind,project_id,title,body,meta_json,basis_fingerprint,basis_commit,created_at,dismissed_at) VALUES('nudge-one','test','project','Title','Body','{}','fingerprint','commit',1,2)"
  );
  CHECK_FALSE(holder::ai::all_nudge_dismissals_are_durable(f.db));
  CHECK(holder::ai::backfill_nudge_dismissals(f.db) == 1);
  CHECK(holder::ai::all_nudge_dismissals_are_durable(f.db));
  CHECK(holder::ai::backfill_nudge_dismissals(f.db) == 0);
  f.db.exec("DELETE FROM ai_nudges");
  std::ofstream(
      std::filesystem::path(f.project.root_path) / "ai_nudge_dismissals/nu/dg/._nudge-one.json"
  ) << "left by macOS";
  CHECK(holder::ai::restore_nudge_dismissals(f.db, f.project) == 1);
  const auto restored = holder::ai::AiNudgeRepo(f.db).find_by_id("nudge-one");
  REQUIRE(restored.has_value());
  CHECK(restored->dismissed);
  CHECK(restored->title == "Title");
  CHECK(restored->body == "Body");
  CHECK(restored->basis_fingerprint == "fingerprint");
  CHECK(restored->basis_commit == "commit");
}

TEST_CASE("AI durability reports missing schemas and encryption keys", "[durability]") {
  DurabilityFixture f;
  SECTION("schema unavailable") {
    f.db.exec("DROP TABLE ai_thread_compaction_state; DROP TABLE ai_nudges");
    REQUIRE_THROWS(holder::ai::backfill_thread_compaction_states(f.db));
    REQUIRE_THROWS(holder::ai::all_thread_compaction_states_are_durable(f.db));
    REQUIRE_THROWS(holder::ai::persist_nudge_dismissal(f.db, "missing"));
    REQUIRE_THROWS(holder::ai::backfill_nudge_dismissals(f.db));
    REQUIRE_THROWS(holder::ai::all_nudge_dismissals_are_durable(f.db));
  }
  SECTION("encryption key absent") {
    f.db.exec("UPDATE projects SET privacy_mode='encrypted_git', project_key_id=NULL");
    REQUIRE_THROWS(holder::ai::persist_thread_compaction_state(f.db, {"thread-one", {}, {}, {}, 12})
    );
    std::filesystem::create_directories(f.state_path().parent_path());
    std::ofstream(f.state_path()) << "encrypted";
    REQUIRE_THROWS(holder::ai::restore_thread_compaction_states(f.db, f.project));
    f.db.exec(
        "INSERT INTO ai_nudges(nudge_id,kind,project_id,title,body,meta_json,created_at,dismissed_at) VALUES('nudge-one','test','project','Title','Body','{}',1,2)"
    );
    REQUIRE_THROWS(holder::ai::persist_nudge_dismissal(f.db, "nudge-one"));
    const auto path = std::filesystem::path(f.project.root_path) /
                      "ai_nudge_dismissals/nu/dg/nudge-one.json";
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << "encrypted";
    REQUIRE_THROWS(holder::ai::restore_nudge_dismissals(f.db, f.project));
  }
  check_no_busy_statements(f.db);
}

TEST_CASE("AI nudge restore rejects corrupt tombstones and SQL failures", "[durability]") {
  DurabilityFixture f;
  nlohmann::json body = {
      {"version", 1},
      {"nudge_id", "nudge-one"},
      {"project_id", "project"},
      {"kind", "test"},
      {"title", "Title"},
      {"body", "Body"},
      {"meta_json", nlohmann::json::object()},
      {"card_id", nullptr},
      {"basis_fingerprint", nullptr},
      {"basis_commit", nullptr},
      {"created_at", 1},
      {"dismissed_at", 2}
  };
  std::string expected;
  SECTION("version") {
    body["version"] = 2;
    expected = "unsupported";
  }
  SECTION("invalid dismissal") {
    body["dismissed_at"] = 0;
    expected = "invalid";
  }
  SECTION("wrong project") {
    body["project_id"] = "another";
    expected = "mismatch";
  }
  SECTION("wrong filename") {
    body["nudge_id"] = "nudge-two";
    expected = "mismatch";
  }
  SECTION("prepare fails") {
    f.db.exec("DROP TABLE ai_nudges");
    expected = "prepare";
  }
  SECTION("insert fails") {
    f.db.exec(
        "CREATE TRIGGER reject_nudge BEFORE INSERT ON ai_nudges BEGIN SELECT RAISE(ABORT, 'test'); END"
    );
    expected = "restore nudge dismissal failed";
  }
  const auto path = std::filesystem::path(f.project.root_path) /
                    "ai_nudge_dismissals/nu/dg/nudge-one.json";
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path) << body.dump();
  REQUIRE_THROWS_WITH(
      holder::ai::restore_nudge_dismissals(f.db, f.project),
      Catch::Matchers::ContainsSubstring(expected)
  );
  check_no_busy_statements(f.db);
}

TEST_CASE("Startup skips a locked project and finishes it next time", "[durability][locks]") {
  DurabilityFixture f;
  const auto root = std::filesystem::path(f.project.root_path);
  f.db.exec(
      "INSERT INTO ai_thread_compaction_state VALUES('thread-one','summary','[]','message-last',12)"
  );
  f.db.exec(
      "INSERT INTO ai_nudges(nudge_id,kind,project_id,title,body,meta_json,created_at,dismissed_at) VALUES('nudge-one','test','project','Title','Body','{}',1,2)"
  );
  const auto lock = root / ".git" / "index.lock";
  std::ofstream(lock).close();

  CHECK(holder::ai::backfill_ai_thread_manifests(f.db) == 0);
  CHECK(holder::ai::backfill_thread_compaction_states(f.db) == 0);
  CHECK(holder::ai::backfill_nudge_dismissals(f.db) == 0);
  const auto manifest = root / ".holder" / "project.json";
  const auto saved = root / "project.json.saved";
  std::filesystem::rename(manifest, saved);
  REQUIRE_NOTHROW(holder::app::backfill_project_manifests(f.db));
  CHECK_FALSE(std::filesystem::exists(manifest));

  std::filesystem::remove(lock);
  std::filesystem::remove(saved);
  holder::app::backfill_project_manifests(f.db);
  CHECK(std::filesystem::exists(manifest));
  CHECK(holder::ai::backfill_ai_thread_manifests(f.db) == 1);
  CHECK(holder::ai::backfill_thread_compaction_states(f.db) == 1);
  CHECK(holder::ai::backfill_nudge_dismissals(f.db) == 1);
}

TEST_CASE("One damaged project doesn't stop startup for the others", "[durability]") {
  DurabilityFixture f;
  const auto add_ai_rows = [&](const std::string& project_id, const std::string& name) {
    f.db.exec(("INSERT INTO ai_thread_compaction_state VALUES('thread-" + name +
               "','summary','[]','message-last',12)")
                  .c_str());
    f.db.exec(("INSERT INTO ai_nudges(nudge_id,kind,project_id,title,body,meta_json,created_at,"
               "dismissed_at) VALUES('nudge-" +
               name + "','test','" + project_id + "','Title','Body','{}',1,2)")
                  .c_str());
  };
  add_ai_rows("project", "one");
  // One on each side of the healthy project, whichever order they're visited in.
  for (const std::string name : {"aaa", "zzz"}) {
    holder::model::Project input;
    input.project_id = name;
    input.name = name;
    input.privacy_mode = "plain";
    input.created_at = input.updated_at = name == "aaa" ? 1 : 20;
    const auto damaged = holder::project::ProjectStore(f.db).create(
        input,
        [] {
          return "unused";
        },
        f.root / "projects"
    );
    holder::model::AiThread thread;
    thread.thread_id = "thread-" + name;
    thread.project_id = name;
    thread.title = "Conversation";
    thread.created_at = thread.updated_at = 11;
    holder::ai::AiThreadRepo(f.db).create(thread);
    add_ai_rows(name, name);
    std::filesystem::remove_all(damaged.root_path);
    std::ofstream(damaged.root_path) << "not a folder";
  }
  const auto manifest = std::filesystem::path(f.project.root_path) / ".holder" / "project.json";
  std::filesystem::remove(manifest);

  REQUIRE_NOTHROW(holder::app::backfill_project_manifests(f.db));
  CHECK(std::filesystem::exists(manifest));
  CHECK(holder::ai::backfill_ai_thread_manifests(f.db) == 1);
  CHECK(holder::ai::backfill_thread_compaction_states(f.db) == 1);
  CHECK(holder::ai::backfill_nudge_dismissals(f.db) == 1);
}

TEST_CASE("A planted Home mark doesn't stop startup", "[durability][home]") {
  DurabilityFixture f;
  const auto root = std::filesystem::path(f.project.root_path);
  std::filesystem::create_directories(root / ".holder" / "home");
  std::ofstream(root / ".holder" / "home" / "home.json") << "hello";
  std::filesystem::remove(root / ".holder" / "project.json");

  REQUIRE_NOTHROW(holder::app::backfill_project_manifests(f.db));
  CHECK(std::filesystem::exists(root / ".holder" / "project.json"));
}

TEST_CASE("AI thread manifest backfill only writes missing manifests", "[durability]") {
  DurabilityFixture f;
  CHECK(holder::ai::backfill_ai_thread_manifests(f.db) == 1);
  CHECK(holder::ai::backfill_ai_thread_manifests(f.db) == 0);
  CHECK_FALSE(holder::ai::persist_nudge_dismissal(f.db, "missing"));
}
