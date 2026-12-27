#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace home = holder::home;
using holder::model::Project;

// A device with its own files, database and keys.
struct Device {
  Device(const fs::path& dir, const std::string& name)
      : root(dir / name),
        db((fs::create_directories(root / "keys"),
            holder::test::open_db_with_schema(root / "holder.db"))),
        fts(db) {}

  template <class Body> auto use(const Body& body) {
    holder::test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string());
    return body();
  }

  std::optional<Project> start() {
    return use([&] {
      return holder::project::ensure_default_project(
          db,
          holder::identity::uuid_v4,
          root / "projects",
          &fts,
          &git
      );
    });
  }

  Project make(const std::string& name, const std::string& remote = "", bool encrypted = true) {
    return use([&] {
      Project project;
      project.name = name;
      project.privacy_mode = encrypted ? "encrypted_git" : "plain";
      if (!remote.empty()) project.git_remote_url = remote;
      project.created_at = project.updated_at = 1;
      return holder::project::ProjectStore(db, &git)
          .create(project, holder::identity::uuid_v4, root / "projects");
    });
  }

  std::string write_card(const Project& project, const std::string& title) {
    return use([&] {
      holder::model::Card card;
      card.card_id = holder::identity::uuid_v4();
      card.project_id = project.project_id;
      card.title = title;
      card.created_at = card.updated_at = 1;
      holder::card::CardStore(db, &fts, nullptr, &git).create(card, title);
      return card.card_id;
    });
  }

  home::ProjectListChanges settle() {
    return use([&] {
      return home::settle_project_list(db, git, ++now);
    });
  }

  // As an app syncs a project: both ways, and with it whatever that brings.
  void sync(const std::string& id) {
    const auto result = use([&] {
      return holder::sync::run_project_sync(
          db,
          &fts,
          git,
          id,
          {.pull = has_synced(id), .push = true, .branch = "", .now = ++now}
      );
    });
    INFO(result.pull.error_message.value_or("") << result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
    synced.push_back(id);
  }

  void set_remote(const std::string& id, const std::optional<std::string>& address) {
    repo().update_git_remote(id, address, ++now);
  }

  nlohmann::json listed(const std::string& id) {
    return use([&]() -> nlohmann::json {
      for (const auto& record : home::list_home_records(home(), home::kProjectRecords).records)
        if (record.id == id) return record.body;
      return nullptr;
    });
  }

  Project home() {
    const auto projects = repo().list();
    const auto found = std::ranges::find_if(projects, home::is_home);
    REQUIRE(found != projects.end());
    return *found;
  }

  bool has_synced(const std::string& id) {
    return std::ranges::find(synced, id) != synced.end() ||
           fs::exists(fs::path(repo().get(id)->root_path) / holder::project::kPendingRecoveryPath);
  }

  holder::project::ProjectRepo repo() { return holder::project::ProjectRepo(db); }

  fs::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts;
  holder::git::RealGitOps git;
  std::vector<std::string> synced;
  long long now = 100;
};

struct World {
  World()
      : dir(holder::test::make_temp_dir()),
        laptop(dir, "laptop"),
        phone(dir, "phone") {
    laptop.start();
    home_id = laptop.home().project_id;
    laptop.set_remote(home_id, server("home"));
    laptop.sync(home_id);
  }

  std::string server(const std::string& name) {
    const auto path = dir / "server" / (name + ".git");
    if (fs::exists(path)) return path.string();
    fs::create_directories(path);
    git_libgit2_init();
    git_repository* repo = nullptr;
    REQUIRE(git_repository_init(&repo, path.string().c_str(), 1) == 0);
    git_repository_free(repo);
    git_libgit2_shutdown();
    return path.string();
  }

  // Gives the phone Home's address and key, and nothing else.
  void open_home_on_phone() {
    auto project = laptop.home();
    const auto key = laptop.use([&] {
      return holder::privacy::export_project_key(project.project_id, *project.project_key_id);
    });
    project.root_path = (phone.root / "projects" / "home").string();
    phone.use([&] {
      holder::privacy::import_project_key(project.project_id, *project.project_key_id, key);
      phone.git.open_or_init(project.root_path);
      std::ofstream(fs::path(project.root_path) / holder::project::kPendingRecoveryPath).close();
      phone.repo().create(project);
    });
    phone.sync(home_id);
    phone.use([&] {
      home::make_home(phone.git, project);
    });
    phone.settle();
  }

  fs::path dir;
  Device laptop;
  Device phone;
  std::string home_id;
};

} // namespace

TEST_CASE("A second device that opens Home gets every project", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto secret = laptop.make("Research", world.server("research"));
  const auto card = laptop.write_card(secret, "Only for Alice");
  const auto plain = laptop.make("Recipes", world.server("recipes"), false);
  const auto unsynced = laptop.make("Not synced");
  for (const auto& project : {secret, plain})
    laptop.sync(project.project_id);
  CHECK(laptop.settle().recorded == 3);
  CHECK(laptop.settle().recorded == 0);
  laptop.sync(home_id);

  world.open_home_on_phone();
  REQUIRE(phone.repo().get(secret.project_id));
  REQUIRE(phone.repo().get(plain.project_id));
  CHECK_FALSE(phone.repo().get(unsynced.project_id));
  CHECK(phone.listed(unsynced.project_id)["name"] == "Not synced");
  // Nothing is committed here before the first sync.
  CHECK(phone.has_synced(secret.project_id));
  phone.sync(secret.project_id);
  phone.sync(plain.project_id);
  const auto opened = *phone.repo().get(secret.project_id);
  CHECK(opened.name == "Research");
  CHECK(fs::path(opened.root_path).parent_path() == phone.root / "projects");
  CHECK(phone.use([&] {
    return holder::card::CardStore(phone.db, &phone.fts, nullptr, &phone.git).get(card)->title;
  }) == "Only for Alice");

  // It was the same list, so there was nothing to add to it.
  CHECK(phone.settle().recorded == 0);

  // A project added on the phone appears on the laptop when Home syncs.
  const auto garden = phone.make("Garden", world.server("garden"));
  phone.sync(garden.project_id);
  phone.sync(home_id);
  laptop.sync(home_id);
  REQUIRE(laptop.repo().get(garden.project_id));
  laptop.sync(garden.project_id);
}

TEST_CASE("The list is private to Home", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research", world.server("research"));
  laptop.settle();
  const auto path = fs::path(laptop.home().root_path) / ".holder/home/projects" /
                    (project.project_id + ".json");
  std::ifstream input(path, std::ios::binary);
  const std::string raw{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  CHECK(raw.starts_with("HolderPriv1\n"));
  const auto record = laptop.listed(project.project_id);
  CHECK(record.contains("key:" + *project.project_key_id));
  CHECK_FALSE(laptop.listed(world.home_id).is_object());
}

TEST_CASE("A project taken off one device stays on the others", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Research", world.server("research"));
  laptop.sync(project.project_id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.sync(project.project_id);

  phone.repo().remove(project.project_id);
  CHECK(phone.settle().opened == 0);
  phone.sync(home_id);
  laptop.sync(home_id);
  CHECK(phone.listed(project.project_id).is_object());
  CHECK(laptop.repo().get(project.project_id));
  CHECK_FALSE(phone.repo().get(project.project_id));
}

TEST_CASE("The other devices follow a project to a new address", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Research", world.server("research"));
  laptop.sync(project.project_id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.sync(project.project_id);

  const auto moved = world.server("moved");
  laptop.set_remote(project.project_id, moved);
  laptop.sync(home_id);
  // A device that is behind doesn't put the old address back.
  CHECK(phone.settle().recorded == 0);
  phone.sync(home_id);
  CHECK(phone.repo().get(project.project_id)->git_remote_url == moved);
  CHECK(phone.settle().moved == 0);
  phone.sync(home_id);
  laptop.sync(home_id);
  CHECK(laptop.repo().get(project.project_id)->git_remote_url == moved);

  // Not syncing it from one device is that device's business.
  phone.set_remote(project.project_id, std::nullopt);
  CHECK(phone.settle().recorded == 0);
  CHECK(phone.listed(project.project_id)["git_remote_url"] == moved);
}

TEST_CASE("Two ways to reach one repository are both kept", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research", "https://alice:secret@example.com/alice/research");
  laptop.settle();
  CHECK(
      laptop.listed(project.project_id)["git_remote_url"] == "https://example.com/alice/research"
  );
  laptop.set_remote(project.project_id, "git@example.com:alice/research.git");
  const auto changes = laptop.settle();
  CHECK(changes.recorded == 0);
  CHECK(changes.moved == 0);
}

TEST_CASE(
    "A renamed project isn't renamed back by a device that is behind",
    "[home][project-list]"
) {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Research", world.server("research"));
  laptop.sync(project.project_id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  laptop.repo().update_name(project.project_id, "Reading", 5);
  laptop.sync(home_id);
  phone.sync(home_id);
  CHECK(phone.repo().get(project.project_id)->name == "Research");
  for (int i = 0; i < 2; ++i)
    CHECK(phone.settle().recorded == 0);
  CHECK(phone.listed(project.project_id)["name"] == "Reading");
}

TEST_CASE("A device that had a project first keeps its address", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research", "https://example.com/alice/research.git");
  laptop.settle();
  // As if another device had listed it: this one never saw the list.
  fs::remove(fs::path(laptop.home().root_path) / home::kSeenProjectsPath);
  const std::string own = "https://example.org/alice/research.git";
  laptop.set_remote(project.project_id, own);
  for (int i = 0; i < 2; ++i) {
    const auto changes = laptop.settle();
    CHECK(changes.recorded == 0);
    CHECK(changes.moved == 0);
  }
  CHECK(laptop.repo().get(project.project_id)->git_remote_url == own);
}

TEST_CASE("A record that can't be read is left alone", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research");
  laptop.settle();
  const auto path = fs::path(laptop.home().root_path) / ".holder/home/projects" /
                    (project.project_id + ".json");
  std::ofstream(path) << "damaged";
  const auto other = laptop.make("Garden");
  CHECK(laptop.settle().recorded == 1);
  CHECK(fs::file_size(path) == 7);
  CHECK(laptop.listed(other.project_id).is_object());
}

TEST_CASE("Addresses of the same repository", "[git][project-list]") {
  using holder::git::same_repository;
  const std::string https = "https://github.com/alice/notes.git";
  for (const std::string other :
       {"git@github.com:alice/notes.git",
        "https://GitHub.com/alice/notes",
        "https://token@github.com/alice/notes/",
        "ssh://git@github.com:22/alice/notes.git"})
    CHECK(same_repository(https, other));
  CHECK_FALSE(same_repository(https, "git@github.com:bob/notes.git"));
  CHECK_FALSE(same_repository(https, "https://gitlab.com/alice/notes.git"));
  CHECK(same_repository("/srv/notes.git", "/srv/notes.git"));
  CHECK_FALSE(same_repository("/srv/notes.git", "/srv/other.git"));
  CHECK_FALSE(same_repository("C:/notes.git", "D:/notes.git"));
}
