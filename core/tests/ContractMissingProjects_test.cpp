// The projects Home lists that aren't on this device: why, and bringing one back.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace contract = holder::contract;
using Reason = contract::MissingProjectReason;

struct Host {
  fs::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string home_id;

  Host() {
    fs::create_directories(dir / "keys");
    context.projects_root = dir / "projects";
    context.registry_path = dir / "projects.json";
    home_id = contract::ensure_home_project(context).project->project_id;
  }

  contract::Project make(const std::string& name, std::optional<std::string> remote = {}) {
    contract::NewProject request;
    request.name = name;
    request.git_remote_url = std::move(remote);
    return contract::create_project(context, request);
  }

  std::vector<std::string> titles(const std::string& project_id) {
    std::vector<std::string> out;
    for (const auto& card : contract::list_cards(
                                context,
                                project_id,
                                std::nullopt,
                                std::nullopt,
                                contract::ListCardsOrder::SortKeyAsc,
                                10,
                                std::nullopt,
                                false,
                                false,
                                std::nullopt
         )
                                .items)
      out.push_back(card.title);
    return out;
  }

  // As if another device had listed it.
  void list_from_elsewhere(const std::string& id, nlohmann::json record) {
    record["project_id"] = id;
    record["updated_at"] = 1;
    holder::home::put_home_record(git, home(), holder::home::kProjectRecords, id, record);
  }

  holder::model::Project home() { return *holder::project::ProjectRepo(db).get(home_id); }
};

} // namespace

TEST_CASE(
    "A project taken off this device can be brought back with its cards",
    "[contract][projects][project-list]"
) {
  Host host;
  CHECK(contract::list_missing_projects(host.context, false).empty());
  const auto garden = host.make("Garden");
  contract::NewCard card;
  card.title = "Tomatoes";
  contract::create_card(host.context, garden.project_id, card);
  CHECK_THROWS_AS(
      contract::open_missing_project(host.context, garden.project_id),
      contract::Conflict
  );

  contract::delete_project(host.context, garden.project_id);
  auto missing = contract::list_missing_projects(host.context, false);
  REQUIRE(missing.size() == 1);
  CHECK(missing[0].project_id == garden.project_id);
  CHECK(missing[0].name == "Garden");
  CHECK(missing[0].reason == Reason::RemovedHere);
  // It never synced, so its folder is the only place its card is.
  CHECK(missing[0].can_be_opened);
  CHECK_FALSE(missing[0].error);

  const auto back = contract::open_missing_project(host.context, garden.project_id);
  CHECK(fs::equivalent(back.root_path, garden.root_path));
  CHECK(back.name == "Garden");
  CHECK(host.titles(garden.project_id) == std::vector<std::string>{"Tomatoes"});
  CHECK(contract::list_missing_projects(host.context, false).empty());
  // Looking for projects finds it again.
  const auto found = holder::core::ProjectRegistry(host.context.registry_path)
                         .discover_roots(host.dir / "projects");
  CHECK(std::ranges::any_of(found, [&](const fs::path& root) {
    return fs::equivalent(root, back.root_path);
  }));

  // Without its folder there is nothing left here to bring back.
  contract::delete_project(host.context, garden.project_id);
  fs::remove_all(garden.root_path);
  missing = contract::list_missing_projects(host.context, false);
  REQUIRE(missing.size() == 1);
  CHECK(missing[0].reason == Reason::RemovedHere);
  CHECK_FALSE(missing[0].can_be_opened);
  CHECK_THROWS_AS(
      contract::open_missing_project(host.context, garden.project_id),
      contract::Conflict
  );
}

TEST_CASE(
    "A project the person is finished with can be removed from their list",
    "[contract][projects][project-list]"
) {
  Host host;
  const auto garden = host.make("Garden");
  contract::NewCard card;
  card.title = "Tomatoes";
  contract::create_card(host.context, garden.project_id, card);
  const auto remove = [&](const std::string& id) {
    return contract::remove_missing_project(host.context, id);
  };
  CHECK_THROWS_AS(remove(garden.project_id), contract::Conflict);
  CHECK_THROWS_AS(remove(host.home_id), contract::Conflict);
  CHECK_THROWS_AS(remove("unknown"), contract::NotFound);

  contract::delete_project(host.context, garden.project_id);
  CHECK(contract::list_missing_projects(host.context, true).empty());
  CHECK(remove(garden.project_id).name == "Garden");
  CHECK(remove(garden.project_id).project_id == garden.project_id);
  CHECK(contract::list_missing_projects(host.context, false).empty());
  const auto removed = contract::list_missing_projects(host.context, true);
  REQUIRE(removed.size() == 1);
  CHECK(removed[0].can_be_opened);

  contract::open_missing_project(host.context, garden.project_id);
  CHECK(host.titles(garden.project_id) == std::vector<std::string>{"Tomatoes"});
  CHECK(contract::list_missing_projects(host.context, true).empty());
  // It is as if it had never been removed.
  contract::delete_project(host.context, garden.project_id);
  CHECK(contract::list_missing_projects(host.context, false).size() == 1);
}

TEST_CASE("A project with nothing in it isn't offered back", "[contract][projects][project-list]") {
  Host host;
  const auto empty = host.make("Empty");
  contract::delete_project(host.context, empty.project_id);
  CHECK(contract::list_missing_projects(host.context, false).empty());
  // A file the person put in its folder is theirs, whatever it is.
  std::ofstream(fs::path(empty.root_path) / ".DS_Store") << "x";
  CHECK(contract::list_missing_projects(host.context, false).empty());
  std::ofstream(fs::path(empty.root_path) / "notes.txt") << "mine";
  CHECK(contract::list_missing_projects(host.context, false).size() == 1);

  // With a server, there may be cards to fetch.
  contract::NewProject request;
  request.name = "Garden";
  request.git_remote_url = (host.dir / "nowhere.git").string();
  const auto garden = contract::create_project(host.context, request);
  contract::delete_project(host.context, garden.project_id);
  CHECK(contract::list_missing_projects(host.context, false).size() == 2);
}

TEST_CASE("The folder a project had last is brought back", "[contract][projects][project-list]") {
  Host host;
  const auto add_card = [&](const std::string& project_id, const std::string& title) {
    contract::NewCard card;
    card.title = title;
    contract::create_card(host.context, project_id, card);
  };
  const bool has_registry = GENERATE(true, false);
  if (!has_registry) host.context.registry_path.clear();
  const auto garden = host.make("Garden", (host.dir / "nowhere.git").string());
  add_card(garden.project_id, "First folder");
  const auto token = contract::export_project_recovery_token(
      host.context,
      garden.project_id,
      {.pin = "velvet badger lantern"}
  );
  contract::delete_project(host.context, garden.project_id);

  // Opened from its file, it gets another folder.
  contract::import_recovery_token_global(
      host.context,
      {.pin = "velvet badger lantern", .recovery_token = token.recovery_token}
  );
  const auto second = contract::get_project(host.context, garden.project_id);
  REQUIRE_FALSE(fs::equivalent(second.root_path, garden.root_path));
  // As once it had synced: this one is whole too.
  if (GENERATE(true, false)) {
    fs::remove(fs::path(second.root_path) / holder::project::kPendingRecoveryPath);
    holder::project::write_project_manifest(
        host.git,
        *holder::project::ProjectRepo(host.db).get(garden.project_id)
    );
    host.git.commit("Restore encrypted project metadata");
  }
  add_card(garden.project_id, "Newest");
  contract::delete_project(host.context, garden.project_id);

  const auto back = contract::open_missing_project(host.context, garden.project_id);
  CHECK(fs::equivalent(back.root_path, second.root_path));
  CHECK(host.titles(garden.project_id) == std::vector<std::string>{"Newest"});
}

TEST_CASE("A phone finds the folder a project had", "[contract][projects][project-list]") {
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  fs::create_directories(dir / "keys");
  std::ifstream schema(SCHEMA_SQL_PATH);
  const std::string sql{std::istreambuf_iterator<char>(schema), std::istreambuf_iterator<char>()};
  // As Android opens it, without a registry.
  const std::unique_ptr<holder_context, void (*)(holder_context*)> context(
      contract::context_open((dir / "phone").string(), sql),
      [](holder_context* open) {
        contract::context_destroy(open);
      }
  );
  REQUIRE(context->registry_path.empty());
  contract::ensure_home_project(*context);
  contract::NewProject request;
  request.name = "Garden";
  const bool synced = GENERATE(true, false);
  if (synced) request.git_remote_url = (dir / "nowhere.git").string();
  const auto garden = contract::create_project(*context, request);
  contract::NewCard card;
  card.title = "Tomatoes";
  const auto written = contract::create_card(*context, garden.project_id, card);
  contract::delete_project(*context, garden.project_id);

  // Its key may have gone since; Home has it.
  if (!synced) REQUIRE(fs::remove(dir / "keys" / (*garden.project_key_id + ".key")));
  const auto missing = contract::list_missing_projects(*context, false);
  REQUIRE(missing.size() == 1);
  CHECK(missing[0].reason == Reason::RemovedHere);
  CHECK(missing[0].can_be_opened);
  const auto back = contract::open_missing_project(*context, garden.project_id);
  CHECK(fs::equivalent(back.root_path, garden.root_path));
  CHECK(contract::get_card(*context, garden.project_id, written.card_id).title == "Tomatoes");
}

TEST_CASE(
    "Without a note of the last folder, the latest change decides",
    "[contract][projects][project-list]"
) {
  Host host;
  const auto garden = host.make("Garden");
  contract::delete_project(host.context, garden.project_id);
  // A copy that went on being used, and a note from before folders were noted.
  const auto copy = host.dir / "projects" / "garden-2";
  fs::copy(garden.root_path, copy, fs::copy_options::recursive);
  holder::git::GitRepo repo;
  repo.open_or_init(copy);
  repo.write_file("later.txt", "later");
  repo.stage_path("later.txt");
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  repo.commit("Later");
  const auto note = fs::path(host.home().root_path) / holder::home::kSeenProjectsPath;
  std::ofstream(note) << nlohmann::json({{garden.project_id, {{"name", "Garden"}}}});

  const auto back = contract::open_missing_project(host.context, garden.project_id);
  CHECK(fs::equivalent(back.root_path, copy));
}

TEST_CASE(
    "A project brought back without its folder waits for its cards",
    "[contract][projects][project-list]"
) {
  Host host;
  const auto address = (host.dir / "nowhere" / "garden.git").string();
  const auto garden = host.make("Garden", address);
  contract::delete_project(host.context, garden.project_id);
  fs::remove_all(garden.root_path);

  const auto back = contract::open_missing_project(host.context, garden.project_id);
  CHECK(back.git_remote_url == address);
  CHECK(back.project_key_id == garden.project_key_id);
  auto missing = contract::list_missing_projects(host.context, false);
  REQUIRE(missing.size() == 1);
  CHECK(missing[0].reason == Reason::NotFetched);
  CHECK_FALSE(missing[0].can_be_opened);
  CHECK_FALSE(missing[0].error);

  // The sync that can't reach it says why.
  const auto synced = holder::sync::run_project_sync(
      host.db,
      &host.fts,
      host.git,
      garden.project_id,
      {.pull = true, .push = false, .branch = "", .now = 5}
  );
  REQUIRE_FALSE(synced.succeeded());
  missing = contract::list_missing_projects(host.context, false);
  REQUIRE(missing.size() == 1);
  CHECK(missing[0].name == "Garden");
  CHECK(missing[0].error == synced.pull.error_message);
}

TEST_CASE(
    "A project brought back follows the address it moved to",
    "[contract][projects][project-list]"
) {
  Host host;
  const auto garden = host.make("Garden", (host.dir / "old.git").string());
  contract::delete_project(host.context, garden.project_id);
  auto records =
      holder::home::list_home_records(host.home(), holder::home::kProjectRecords).records;
  REQUIRE(records.size() == 1);
  const auto moved = (host.dir / "new.git").string();
  records[0].body["git_remote_url"] = moved;
  host.list_from_elsewhere(garden.project_id, records[0].body);

  const auto back = contract::open_missing_project(host.context, garden.project_id);
  CHECK(fs::equivalent(back.root_path, garden.root_path));
  CHECK(back.git_remote_url == moved);
}

TEST_CASE(
    "Projects only another device has are listed with the reason",
    "[contract][projects][project-list]"
) {
  Host host;
  const auto here = host.make("Here");
  host.list_from_elsewhere(
      "aaaaaaaa-0000-4000-8000-000000000001",
      {{"name", "Never synced"}, {"privacy_mode", "plain"}, {"id_scheme", "uuid7"}}
  );
  host.list_from_elsewhere(
      "aaaaaaaa-0000-4000-8000-000000000002",
      {{"name", "From a newer Holder"},
       {"privacy_mode", "something new"},
       {"id_scheme", "uuid7"},
       {"git_remote_url", "https://example.com/new.git"}}
  );
  const auto damaged = std::string("aaaaaaaa-0000-4000-8000-000000000003");
  std::ofstream(fs::path(host.home().root_path) / ".holder/home/projects" / (damaged + ".json"))
      << "not encrypted";

  const auto missing = contract::list_missing_projects(host.context, false);
  REQUIRE(missing.size() == 3);
  CHECK_FALSE(missing[0].name);
  CHECK(missing[0].project_id == damaged);
  CHECK(missing[0].reason == Reason::CannotOpen);
  CHECK(missing[0].error);
  CHECK(missing[1].name == "From a newer Holder");
  CHECK(missing[1].reason == Reason::CannotOpen);
  CHECK(missing[1].error);
  CHECK(missing[2].name == "Never synced");
  CHECK(missing[2].reason == Reason::NeverSynced);
  for (const auto& project : missing) {
    CHECK_FALSE(project.can_be_opened);
    CHECK_THROWS_AS(
        contract::open_missing_project(host.context, project.project_id),
        contract::Conflict
    );
  }
  CHECK_THROWS_AS(contract::open_missing_project(host.context, "unknown"), contract::NotFound);
  CHECK(
      contract::list_projects(
          host.context,
          std::nullopt,
          std::nullopt,
          std::nullopt,
          std::nullopt,
          100,
          0,
          false
      )
          .size() == 2
  );
}

TEST_CASE(
    "Without Home's key, no project is called damaged",
    "[contract][projects][project-list]"
) {
  Host host;
  host.make("Garden");
  fs::remove_all(host.dir / "keys");
  fs::create_directories(host.dir / "keys");
  CHECK_THROWS_AS(contract::list_missing_projects(host.context, false), contract::KeyMissing);
}

TEST_CASE(
    "A snapshot of Home, and a project restored from it, have none of its private records",
    "[contract][projects][project-list][recovery]"
) {
  Host host;
  contract::NewCard card;
  card.title = "Diary";
  contract::create_card(host.context, host.home_id, card);
  host.list_from_elsewhere(
      "elsewhere",
      {{"name", "Secret garden"},
       {"privacy_mode", "encrypted_git"},
       {"git_remote_url", "ssh://git@secret.example/garden.git"},
       {"project_key_id", "k1"},
       {"key:k1", "secret-key-material"}}
  );
  std::string snapshot;
  std::optional<std::string> cursor;
  do {
    const auto page = contract::read_recovery_snapshot(host.context, host.home_id, cursor, 100);
    for (const auto& line : page.lines)
      snapshot += line + "\n";
    cursor = page.next_cursor;
  } while (cursor);
  REQUIRE(snapshot.find("Diary") != std::string::npos);
  for (const auto* text : {"garden", "secret", "k1", ".holder/home"}) {
    CAPTURE(text);
    CHECK(snapshot.find(text) == std::string::npos);
  }

  contract::RecoverySnapshotRestore request;
  request.project_name = "Copy";
  request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::EncryptedGit;
  request.snapshot = snapshot;
  request.commit_message = "Restore";
  const auto copy = contract::restore_recovery_snapshot(host.context, request);
  CHECK(host.titles(copy.project_id) == std::vector<std::string>{"Welcome to Holder", "Diary"});
  // Nor is it a Home, so it can be shared.
  CHECK_FALSE(copy.is_home);
  CHECK(copy.can_be_shared);
  CHECK_FALSE(fs::exists(fs::path(copy.root_path) / holder::home::kHomeDir));
}
