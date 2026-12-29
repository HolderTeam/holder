#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "home/Home.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "sync/ProjectSyncOperation.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

namespace {

namespace home = holder::home;
using holder::model::Project;

struct Device {
  Device(const std::filesystem::path& dir, const std::string& name)
      : root(dir / name),
        db((std::filesystem::create_directories(root),
            holder::test::open_db_with_schema(root / "holder.db"))),
        fts(db) {}

  // As the app does it each time it starts.
  std::optional<Project> start() {
    return holder::project::ensure_default_project(
        db,
        holder::identity::uuid_v4,
        root / "projects",
        &fts,
        &git
    );
  }

  Project make(const std::string& name, long long created_at, bool encrypted = true) {
    Project project;
    project.name = name;
    project.privacy_mode = encrypted ? "encrypted_git" : "plain";
    project.created_at = project.updated_at = created_at;
    return holder::project::ProjectStore(db, &git)
        .create(project, holder::identity::uuid_v4, root / "projects");
  }

  Project get(const std::string& id) { return *holder::project::ProjectRepo(db).get(id); }

  holder::sync::ProjectSyncResult pull(const std::string& id, long long now) {
    return holder::sync::run_project_sync(
        db,
        &fts,
        git,
        id,
        {.pull = true, .push = false, .branch = "", .now = now}
    );
  }

  // Another copy of a project, on this device.
  Project open(Project project) {
    project.git_remote_url = project.root_path;
    project.root_path = (root / "opened").string();
    holder::project::ProjectRepo(db).create(project);
    const auto result = pull(project.project_id, 2);
    INFO(result.pull.error_message.value_or(""));
    REQUIRE(result.succeeded());
    return get(project.project_id);
  }

  std::filesystem::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts;
  holder::git::RealGitOps git;
};

struct World {
  World()
      : dir(holder::test::make_temp_dir()),
        keystore(
            (std::filesystem::create_directories(dir / "keys"), "HOLDER_TEST_KEYSTORE_DIR"),
            (dir / "keys").string()
        ),
        laptop(dir, "laptop"),
        phone(dir, "phone") {}

  std::filesystem::path dir;
  holder::test::EnvGuard keystore;
  Device laptop;
  Device phone;
};

std::string read(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

std::string head(const Project& project) {
  holder::git::GitRepo repo;
  repo.open_or_init(project.root_path);
  return repo.head_oid().value_or("");
}

} // namespace

TEST_CASE("A new Home stays Home when it is renamed", "[home]") {
  World world;
  auto& device = world.laptop;
  auto made = device.start().value();
  CHECK(home::is_home(made));
  CHECK(
      read(std::filesystem::path(made.root_path) / home::kHomeMarkPath).starts_with("HolderPriv1\n")
  );

  holder::project::ProjectRepo(device.db).update_name(made.project_id, "My things", 5);
  holder::project::write_project_manifest(device.git, device.get(made.project_id));
  device.git.commit("Update project metadata");
  const auto other = device.make("Home", 1);
  // This start adds the other project to Home's list; the next has nothing to do.
  CHECK_FALSE(device.start());
  const auto before = head(made);
  CHECK_FALSE(device.start());
  CHECK(home::is_home(device.get(made.project_id)));
  CHECK_FALSE(home::is_any_home(other));
  CHECK(head(made) == before);

  // Read back from its files alone.
  CHECK(home::is_home(holder::project::read_project_manifest(made.root_path)));
}

TEST_CASE("A device from before the mark keeps a private Home", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto work = device.make("Work", 1);
  const auto newer = device.make("Home", 9);
  const auto older = device.make("home", 3);
  CHECK_FALSE(device.start());
  CHECK(home::is_home(older));
  CHECK_FALSE(home::is_any_home(newer));
  CHECK_FALSE(home::is_any_home(work));

  // The mark comes back if it is lost.
  std::filesystem::remove(std::filesystem::path(older.root_path) / home::kHomeMarkPath);
  device.git.open_or_init(older.root_path);
  device.git.remove_path(home::kHomeMarkPath);
  device.git.commit("Lose it");
  device.start();
  CHECK(std::filesystem::exists(std::filesystem::path(older.root_path) / home::kHomeMarkPath));
}

TEST_CASE("A project called Home that others may have isn't made Home", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto project = device.make("Home", 1, GENERATE(true, false));
  if (project.privacy_mode == "encrypted_git") {
    SECTION("it syncs") {
      holder::project::ProjectRepo(device.db)
          .update_git_remote(project.project_id, "https://example.com/home.git", 2);
    }
    SECTION("it has other devices") {
      std::filesystem::create_directories(
          std::filesystem::path(project.root_path) / ".holder/devices"
      );
    }
    SECTION("it was opened from a file") {
      device.git.write_file("note", "x");
      device.git.stage_path("note");
      device.git.commit("Restore encrypted project metadata");
    }
    SECTION("its key isn't here") { device.db.exec("UPDATE projects SET project_key_id = NULL;"); }
  }
  const auto before = head(project);
  CHECK_FALSE(device.start());
  CHECK_FALSE(home::is_any_home(device.get(project.project_id)));
  CHECK(head(project) == before);
}

TEST_CASE("A project that says it is Home isn't believed", "[home]") {
  World world;
  const auto mine = world.phone.start().value();
  const auto theirs = world.laptop.start().value();
  const auto opened = world.phone.open(theirs);
  world.phone.start();

  // The mark arrived, so it can't be shared, but this device's Home is still its own.
  CHECK(home::is_any_home(opened));
  CHECK_FALSE(home::is_home(opened));
  CHECK(home::is_home(mine));
  CHECK_THROWS(home::put_home_record(world.phone.git, opened, "projects", "a", {{"key", "k"}}));
}

TEST_CASE("A mark somebody planted changes nothing", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto mine = device.start().value();
  std::ifstream real(std::filesystem::path(mine.root_path) / home::kHomeMarkPath);
  const std::string another_projects{std::istreambuf_iterator<char>(real), {}};
  REQUIRE_FALSE(another_projects.empty());

  for (const bool encrypted : {false, true}) {
    auto project = device.make("Ordinary", 1, encrypted);
    const auto mark = std::filesystem::path(project.root_path) / home::kHomeMarkPath;
    std::filesystem::create_directories(mark.parent_path());
    for (const auto& planted : {std::string("hello"), std::string("{}"), another_projects}) {
      std::ofstream(mark, std::ios::trunc) << planted;
      CHECK_FALSE(home::is_any_home(project));
      project.name = "Renamed " + std::to_string(planted.size());
      CHECK_NOTHROW(holder::project::write_project_manifest(device.git, project));
    }
  }
}

TEST_CASE("The device's note of its Home is written once", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto mine = device.start().value();
  const auto note = std::filesystem::path(mine.root_path) / home::kThisDevicesHomePath;
  const auto long_ago = std::filesystem::last_write_time(note) - std::chrono::hours(1);
  std::filesystem::last_write_time(note, long_ago);
  device.start();
  // Compared first: Catch2 can't print a file time on macOS.
  const bool untouched = std::filesystem::last_write_time(note) == long_ago;
  CHECK(untouched);
  CHECK(home::is_home(mine));
}

TEST_CASE("Only one project is this device's Home", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto first = device.start().value();
  const auto second = device.make("Second", first.created_at + 10);
  home::make_home(device.git, second);
  device.start();
  CHECK(home::is_home(first));
  CHECK_FALSE(home::is_home(second));
  CHECK(home::is_any_home(second));
}

TEST_CASE("Home can't stop being encrypted", "[home][privacy]") {
  World world;
  auto& device = world.laptop;
  auto made = device.start().value();
  const auto before = head(made);
  made.privacy_mode = "plain";
  CHECK_THROWS(holder::project::write_project_manifest(device.git, made));
  CHECK(head(made) == before);
  CHECK_THROWS(home::make_home(device.git, device.make("Plain", 1, false)));

  const auto path = std::filesystem::path(made.root_path) / ".holder/home/projects/a.json";
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path) << "{}";
  CHECK_FALSE(holder::privacy::run_encryption_safety_check(made.root_path).ok);
}

TEST_CASE("Home keeps records, one encrypted file each", "[home]") {
  World world;
  auto& device = world.laptop;
  const auto made = device.start().value();
  CHECK(home::list_home_records(made, "projects").records.empty());
  home::put_home_record(device.git, made, "projects", "b", {{"key", "secret"}, {"updated_at", 1}});
  home::put_home_record(device.git, made, "projects", "a", {{"new", "field"}});
  const auto path = std::filesystem::path(made.root_path) / ".holder/home/projects/b.json";
  CHECK(read(path).find("secret") == std::string::npos);
  std::ofstream(path.parent_path() / "._b.json") << "left by macOS";

  auto found = home::list_home_records(made, "projects");
  REQUIRE(found.records.size() == 2);
  CHECK(found.records[0].id == "a");
  CHECK(found.records[0].body == nlohmann::json{{"new", "field"}, {"version", 1}});
  CHECK(found.records[1].body.at("key") == "secret");
  CHECK(found.unreadable.empty());

  const auto before = head(made);
  home::put_home_record(device.git, made, "projects", "a", {{"new", "field"}});
  CHECK(head(made) == before);

  std::ofstream(path) << "damaged";
  found = home::list_home_records(made, "projects");
  CHECK(found.records.size() == 1);
  CHECK(found.unreadable == std::vector<std::string>{"b"});

  CHECK(home::remove_home_record(device.git, made, "projects", "b"));
  CHECK_FALSE(home::remove_home_record(device.git, made, "projects", "b"));
  for (const auto* bad : {"", "../a", "A", "a/b", "a.b"}) {
    CHECK_THROWS(home::put_home_record(device.git, made, "projects", bad, {{"a", 1}}));
    CHECK_THROWS(home::put_home_record(device.git, made, bad, "a", {{"a", 1}}));
  }
  CHECK_THROWS(home::put_home_record(device.git, made, "projects", "a", nlohmann::json::array()));
}

TEST_CASE("Records two devices keep in Home are both kept", "[home][sync]") {
  World world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  const auto there = laptop.start().value();
  home::put_home_record(laptop.git, there, "projects", "both", {{"name", "a"}, {"updated_at", 1}});
  const auto here = phone.open(there);
  // As joining a Home will do it.
  home::make_home(phone.git, here);

  home::put_home_record(laptop.git, there, "projects", "laptop", {{"key", "one"}});
  home::put_home_record(laptop.git, there, "projects", "same", {{"key", "their-secret"}});
  home::put_home_record(laptop.git, there, "projects", "both", {{"name", "b"}, {"updated_at", 2}});
  home::put_home_record(phone.git, here, "projects", "phone", {{"key", "two"}});
  home::put_home_record(phone.git, here, "projects", "same", {{"key", "my-secret"}});
  home::put_home_record(
      phone.git,
      here,
      "projects",
      "both",
      {{"name", "a"}, {"url", "u"}, {"updated_at", 3}}
  );

  const auto result = phone.pull(here.project_id, 9);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  const auto found = home::list_home_records(here, "projects");
  CHECK(found.unreadable.empty());
  REQUIRE(found.records.size() == 4);
  CHECK(
      found.records[0].body ==
      nlohmann::json{{"version", 1}, {"name", "b"}, {"url", "u"}, {"updated_at", 3}}
  );
  CHECK(found.records[1].id == "laptop");
  CHECK(found.records[2].id == "phone");
  CHECK(found.records[3].body.at("key") == "their-secret");

  // The one clash is reported, without the secret.
  REQUIRE(result.pull.changes.clashes.size() == 1);
  const auto& clash = result.pull.changes.clashes[0];
  CHECK(clash.path == ".holder/home/projects/same.json");
  CHECK(clash.field == "key");
  CHECK_FALSE(clash.dropped_text);
  CHECK(home::is_home(here));
}
