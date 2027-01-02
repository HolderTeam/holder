#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "model/ConflictError.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Migrations.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "project/ProjectSyncRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace contract = holder::contract;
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
    holder::contract::configure_git_home(root.string());
    return body();
  }

  fs::path known_hosts() const { return root / ".ssh" / "known_hosts"; }
  std::vector<std::string> keys_of(const std::string& host, int port = 22) const {
    return holder::git::known_keys(known_hosts(), host, port);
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
  holder::sync::ProjectSyncResult sync(const std::string& id) {
    auto result = use([&] {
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
    return result;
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

  // As an app removes it.
  void remove(const std::string& id) {
    use([&] {
      const auto list_lock = home::project_is_removed(db, id);
      repo().remove(id);
    });
  }

  // As if another device had written it.
  void put(const std::string& id, const nlohmann::json& record) {
    use([&] {
      home::put_home_record(git, home(), home::kProjectRecords, id, record);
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

  template <class Body> auto as_owner(const Body& body) {
    return use([&] {
      holder_context context(db, fts, &git);
      return body(context);
    });
  }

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

TEST_CASE(
    "Home gives a new checkout its owner's Git credit before the first save",
    "[home][project-list][identities]"
) {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Research", world.server("research"), GENERATE(true, false));
  const auto& id = project.project_id;
  using Preview = contract::GetMyCommitAuthorPreview;
  using Choice = contract::MyCommitAuthorChoiceMode;
  const holder::git::CommitAuthorScope signed_in([](const std::string&) {
    return holder::git::CommitAuthor{"Real Name", "real@example.org"};
  });
  holder::git::GitRepo shared;
  shared.open_existing(project.root_path);
  const auto head = shared.head_oid();
  const auto alias = laptop.as_owner([&](auto& context) {
    const auto preview = contract::get_my_commit_author(context, id, Preview::Pseudonym);
    CHECK_FALSE(laptop.listed(id).contains("save_author"));
    return contract::set_my_commit_author(
        context,
        id,
        {{}, Choice::Pseudonym, preview.name, preview.email}
    );
  });
  CHECK(shared.head_oid() == head);
  const auto setting = laptop.listed(id).at("save_author");
  CHECK(setting.dump().find(alias.email) != std::string::npos);
  const auto record_path = fs::path(laptop.home().root_path) / ".holder/home/projects" /
                           (id + ".json");
  std::ifstream file(record_path);
  REQUIRE(file.good());
  CHECK(
      std::string(std::istreambuf_iterator<char>(file), {}).find(alias.email) == std::string::npos
  );
  CHECK(laptop.settle().recorded == 0);
  laptop.sync(id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  auto credit = [&](Device& device) {
    return device.as_owner([&](auto& context) {
      return contract::get_my_commit_author(context, id, Preview::Current);
    });
  };
  // The encrypted project's metadata hasn't arrived yet. The preference must
  // already be in Git's config when the first pull begins.
  holder::git::GitRepo waiting;
  waiting.open_existing_without_config_changes(phone.repo().get(id)->root_path);
  CHECK(waiting.save_author().author.email == alias.email);
  phone.sync(id);
  const auto inherited = credit(phone);
  CHECK(inherited.email == alias.email);
  CHECK(inherited.mode == contract::MyCommitAuthorMode::Pseudonym);
  phone.write_card(*phone.repo().get(id), "First on the phone");
  phone.as_owner([&](auto& context) {
    const auto history = contract::list_git_authors(context, id, 10, {});
    CHECK(history.items.at(0).email == alias.email);
    CHECK(contract::list_git_author_claims(context, id, {}, 10, {}).items.empty());
    contract::set_my_commit_author(
        context,
        id,
        {inherited.revision, Choice::Anonymous, "Holder", "holder@localhost"}
    );
  });
  CHECK(credit(phone).email == "holder@localhost");
  const auto newer = phone.listed(id).at("save_author");
  CHECK(newer != setting);
  phone.sync(home_id);
  laptop.sync(home_id);
  // An existing checkout keeps its own choice. Settling it can't undo the new default.
  CHECK(credit(laptop).email == alias.email);
  CHECK(laptop.settle().recorded == 0);
  CHECK(laptop.listed(id).at("save_author") == newer);
  CHECK_FALSE(laptop.listed(id).contains("my_identity_id"));
}

TEST_CASE(
    "Home adopts an earlier choice and keeps it distinct from its own",
    "[home][project-list][identities]"
) {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Archive", world.server("archive"));
  holder::git::GitRepo repo;
  repo.open_existing(project.root_path);
  repo.set_save_author({holder::git::AuthorMode::Custom, {"Editor", "editor@example.org"}, {}});
  laptop.as_owner([&](auto& context) {
    contract::set_my_commit_author(
        context,
        home_id,
        {{}, contract::MyCommitAuthorChoiceMode::Anonymous, "Holder", "holder@localhost"}
    );
  });
  laptop.settle();
  REQUIRE(laptop.listed(project.project_id).contains("save_author"));
  SECTION("The project and Home keep separate choices") {}
  SECTION("Damaged evidence cannot disclose a fallback name") {
    auto record = laptop.listed(project.project_id);
    record["save_author"] = 7;
    laptop.put(project.project_id, record);
  }
  const auto expected = laptop.listed(project.project_id).at("save_author");
  laptop.sync(project.project_id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.sync(project.project_id);
  phone.as_owner([&](auto& context) {
    using Preview = contract::GetMyCommitAuthorPreview;
    CHECK(
        contract::get_my_commit_author(context, home_id, Preview::Current).email ==
        "holder@localhost"
    );
    const auto credit =
        contract::get_my_commit_author(context, project.project_id, Preview::Current);
    CHECK(credit.email == (expected.is_string() ? "editor@example.org" : "holder@localhost"));
  });
  phone.settle();
  CHECK(phone.listed(project.project_id).at("save_author") == expected);
}

TEST_CASE("Home carries my choice before the person arrives", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto project = laptop.make("Research", world.server("research"));
  const auto& id = project.project_id;
  const auto alice = laptop.as_owner([&](auto& context) {
    return contract::create_identity(context, id).identity_id;
  });
  holder::git::GitRepo shared;
  shared.open_or_init(project.root_path);
  const auto head = shared.head_oid();
  laptop.as_owner([&](auto& context) {
    CHECK(contract::set_my_identity(context, id, {std::nullopt, alice}).available);
  });
  CHECK(shared.head_oid() == head);
  CHECK(laptop.listed(id)["my_identity_id"] == alice);
  const auto claim = [&](auto& context) {
    const auto me = contract::get_my_identity(context, id);
    REQUIRE(me.available);
    contract::NewClaim name;
    name.subject = {contract::ClaimReferenceObjectType::Identity, alice};
    name.property = "known_as";
    name.value = contract::ClaimText{contract::ClaimTextKind::Text, "Alice"};
    name.asserted_by = me.identity_id;
    return contract::add_claim(context, id, name);
  };
  const auto first = laptop.as_owner(claim);
  CHECK(first.asserted_by == alice);
  laptop.sync(id);
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.as_owner([&](auto& context) {
    const auto waiting = contract::get_my_identity(context, id);
    CHECK(waiting.identity_id == alice);
    CHECK_FALSE(waiting.available);
  });
  phone.sync(id);
  CHECK(phone.as_owner(claim).asserted_by == alice);
  phone.as_owner([&](auto& context) {
    CHECK(contract::list_identities(context, id, std::nullopt, 10, std::nullopt).items.size() == 1);
    contract::set_my_identity(context, id, {alice, std::nullopt});
  });
  phone.sync(home_id);
  laptop.sync(home_id);
  laptop.as_owner([&](auto& context) {
    CHECK_FALSE(contract::get_my_identity(context, id).identity_id);
    CHECK(contract::get_claim(context, id, first.claim_id).asserted_by == alice);
  });
}

TEST_CASE("A choice made before Home stays private until Home is ready", "[home][project-list]") {
  World world;
  auto& phone = world.phone;
  const auto project = phone.make("Plain", "", false);
  const auto& id = project.project_id;
  const auto person = phone.as_owner([&](auto& context) {
    const auto alice = contract::create_identity(context, id).identity_id;
    contract::set_my_identity(context, id, {std::nullopt, alice});
    return alice;
  });
  phone.as_owner([&](auto& context) {
    CHECK(contract::get_my_identity(context, id).identity_id == person);
  });
  SECTION("A new list entry takes the device's choice") {
    world.open_home_on_phone();
    CHECK(phone.listed(id)["my_identity_id"] == person);
    CHECK(phone.settle().recorded == 0);
    phone.sync(world.home_id);
    world.laptop.sync(world.home_id);
    CHECK(world.laptop.listed(id)["my_identity_id"] == person);
  }
  SECTION("A deliberate clear in Home wins over a pending choice") {
    world.laptop.put(id, {{"project_id", id}, {"my_identity_id", nullptr}});
    world.laptop.sync(world.home_id);
    world.open_home_on_phone();
    phone.as_owner([&](auto& context) {
      CHECK_FALSE(contract::get_my_identity(context, id).identity_id);
    });
  }
  // Without the field, a stale device copy would now reappear.
  auto entry = phone.listed(id);
  entry.erase("my_identity_id");
  phone.put(id, entry);
  phone.settle();
  phone.as_owner([&](auto& context) {
    CHECK_FALSE(contract::get_my_identity(context, id).identity_id);
  });
}

TEST_CASE("Home can have a choice without listing its own key", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, id] = world;
  const auto me = laptop.as_owner([&](auto& context) {
    const auto person = contract::create_identity(context, id);
    return contract::set_my_identity(context, id, {std::nullopt, person.identity_id});
  });
  laptop.sync(id);
  world.open_home_on_phone();
  CHECK_FALSE(phone.listed(id).is_object());
  phone.as_owner([&](auto& context) {
    const auto saved = contract::get_my_identity(context, id);
    CHECK(saved.identity_id == me.identity_id);
    CHECK(saved.available);
  });
}

TEST_CASE("Taking over a Home keeps its choice with its people", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto from = laptop.home();
  const auto to = laptop.make("Other Home");
  const auto person = laptop.as_owner([&](auto& context) {
    const auto id = contract::create_identity(context, from.project_id).identity_id;
    contract::set_my_identity(context, from.project_id, {std::nullopt, id});
    return id;
  });
  laptop.use([&] {
    home::make_home(laptop.git, to);
    auto mark = home::home_mark(to);
    mark["future"] = 42;
    nlohmann::json expected = person;
    SECTION("The destination has never chosen") {}
    SECTION("The destination has its own choice") {
      expected = holder::identity::uuid_v4();
      mark["my_identity_id"] = expected;
    }
    SECTION("The destination has cleared its choice") {
      expected = nullptr;
      mark["my_identity_id"] = nullptr;
    }
    home::update_home_mark(laptop.git, to, mark);
    const auto lock = home::hold_project_list();
    home::carry_over_project_list(laptop.db, laptop.git, from, to, ++laptop.now);
    const auto result = home::home_mark(to);
    CHECK(result.at("my_identity_id") == expected);
    CHECK(result.at("project_id") == to.project_id);
    CHECK(result.at("future") == 42);
    CHECK(home::home_mark(from).at("my_identity_id") == person);
  });
}

TEST_CASE(
    "My choice preserves the rest of the list and refuses damaged records",
    "[home][project-list]"
) {
  World world;
  auto& laptop = world.laptop;
  auto project = laptop.make("Research");
  const auto& id = project.project_id;
  laptop.settle();
  auto record = laptop.listed(id);
  record["future"] = 42;
  laptop.put(id, record);
  laptop.as_owner([&](auto& context) {
    const auto alice = contract::create_identity(context, id).identity_id;
    contract::set_my_identity(context, id, {std::nullopt, alice});
    auto changed = laptop.listed(id);
    CHECK(changed["future"] == 42);
    CHECK(changed["my_identity_id"] == alice);
    changed["my_identity_id"] = 123;
    laptop.put(id, changed);
    CHECK_THROWS_AS(contract::get_my_identity(context, id), contract::DataCorrupted);
    CHECK_THROWS_AS(
        contract::set_my_identity(context, id, {std::nullopt, alice}),
        contract::DataCorrupted
    );
    CHECK(laptop.listed(id) == changed);
  });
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

  phone.remove(project.project_id);
  CHECK(phone.settle().opened == 0);
  phone.sync(home_id);
  laptop.sync(home_id);
  CHECK(phone.listed(project.project_id).is_object());
  CHECK(laptop.repo().get(project.project_id));
  CHECK_FALSE(phone.repo().get(project.project_id));
}

TEST_CASE("A project removed from the list goes from it on every device", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto finished = laptop.make("Finished", world.server("finished"));
  const auto id = finished.project_id;
  laptop.write_card(finished, "Report");
  laptop.sync(id);
  laptop.sync(home_id);
  const auto folders = [](const std::string&) {
    return std::vector<fs::path>{};
  };
  const auto missing = [&](Device& device, bool removed = false) {
    return device.use([&] {
      return home::missing_projects(device.db, folders, removed);
    });
  };
  const auto remove_from_list = [&](Device& device) {
    return device.use([&] {
      return home::remove_missing_project(device.db, device.git, id, folders, ++device.now);
    });
  };
  // Not while its cards are here.
  CHECK_THROWS_AS(remove_from_list(laptop), holder::model::ConflictError);

  SECTION("A new device doesn't open it, and can bring it back") {
    laptop.remove(id);
    const auto before = laptop.listed(id);
    REQUIRE(remove_from_list(laptop));
    CHECK(missing(laptop).empty());
    REQUIRE(missing(laptop, true).size() == 1);
    // Home keeps the key, which may be the only one there is.
    const auto after = laptop.listed(id);
    for (const auto& [field, value] : before.items())
      if (field != "updated_at") CHECK(after.at(field) == value);
    laptop.sync(home_id);

    world.open_home_on_phone();
    CHECK_FALSE(phone.repo().get(id));
    CHECK(missing(phone).empty());
    REQUIRE(missing(phone, true).size() == 1);

    REQUIRE(phone.use([&] {
      return home::open_missing_project(phone.db, &phone.fts, phone.git, id, folders, ++phone.now);
    }));
    phone.sync(id);
    CHECK(phone.use([&] {
      return holder::card::CardRepo(phone.db).list_all(id).size();
    }) == 1);
    CHECK(missing(phone, true).empty());
    phone.sync(home_id);
    laptop.sync(home_id);
    CHECK(missing(laptop, true).empty());
    CHECK(missing(laptop).size() == 1);
  }

  SECTION("Bringing it back keeps what Home learns meanwhile") {
    laptop.remove(id);
    fs::remove_all(finished.root_path);
    REQUIRE(remove_from_list(laptop));
    const auto moved = world.server("moved");
    int syncs = 0;
    laptop.use([&] {
      const auto home_syncs = [&](const std::string&) {
        const auto home_project = *laptop.repo().get(home_id);
        auto record = *home::get_home_record(home_project, "projects", id);
        record["git_remote_url"] = moved;
        home::put_home_record(laptop.git, home_project, "projects", id, record);
        ++syncs;
        return std::vector<fs::path>{};
      };
      REQUIRE(home::open_missing_project(
          laptop.db,
          &laptop.fts,
          laptop.git,
          id,
          home_syncs,
          ++laptop.now
      ));
    });
    CHECK(syncs == 1);
    CHECK(laptop.listed(id)["git_remote_url"] == moved);
    CHECK_FALSE(laptop.listed(id).contains("removed_at"));
  }

  SECTION("It doesn't come back while Home can't note it") {
    laptop.remove(id);
    REQUIRE(remove_from_list(laptop));
    const auto open = [&] {
      return laptop.use([&] {
        return home::open_missing_project(
            laptop.db,
            &laptop.fts,
            laptop.git,
            id,
            folders,
            ++laptop.now
        );
      });
    };
    const auto lock = fs::path(laptop.repo().get(home_id)->root_path) / ".git/index.lock";
    std::ofstream(lock).put(' ');
    CHECK_THROWS(open());
    CHECK_FALSE(laptop.repo().get(id));
    CHECK(missing(laptop, true).size() == 1);
    fs::remove(lock);
    CHECK(open());
    CHECK_FALSE(laptop.listed(id).contains("removed_at"));
  }

  SECTION("One that only another device has is listed again once it syncs") {
    const auto recipes = laptop.make("Recipes");
    laptop.sync(home_id);
    world.open_home_on_phone();
    REQUIRE(phone.use([&] {
      return home::remove_missing_project(
          phone.db,
          phone.git,
          recipes.project_id,
          folders,
          ++phone.now
      );
    }));
    phone.sync(home_id);
    laptop.sync(home_id);
    laptop.settle();
    CHECK(laptop.listed(recipes.project_id).contains("removed_at"));
    laptop.set_remote(recipes.project_id, world.server("recipes"));
    laptop.sync(recipes.project_id);
    laptop.sync(home_id);
    CHECK_FALSE(laptop.listed(recipes.project_id).contains("removed_at"));
    phone.sync(home_id);
    CHECK(phone.repo().get(recipes.project_id));
  }

  SECTION("A device that has it keeps it, without listing it again") {
    world.open_home_on_phone();
    phone.sync(id);
    phone.sync(home_id);
    laptop.sync(home_id);
    laptop.remove(id);
    REQUIRE(remove_from_list(laptop));
    laptop.sync(home_id);
    phone.sync(home_id);
    phone.settle();
    CHECK(phone.repo().get(id));
    phone.sync(home_id);
    laptop.sync(home_id);
    laptop.settle();
    CHECK(missing(laptop).empty());
    CHECK_FALSE(laptop.repo().get(id));
    // Nor when it goes from there too.
    phone.remove(id);
    phone.settle();
    CHECK(missing(phone).empty());
  }

  SECTION("Opened from a file, it is listed again") {
    laptop.remove(id);
    REQUIRE(remove_from_list(laptop));
    laptop.use([&] {
      laptop.repo().create(finished);
    });
    laptop.settle();
    laptop.remove(id);
    CHECK(missing(laptop, true).empty());
    CHECK(missing(laptop).size() == 1);
  }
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

// Two Homes that became one: the laptop's list has one address, and the phone has the project at
// another, with a card of its own there.
TEST_CASE("The address that works is kept, with the cards of both", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto research = laptop.make("Research", world.server("one"));
  const auto id = research.project_id;
  laptop.write_card(research, "Both");
  laptop.sync(id);
  fs::copy(dir / "server" / "one.git", dir / "server" / "two.git", fs::copy_options::recursive);
  const auto one = world.server("one");
  const auto two = world.server("two");
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.set_remote(id, two);
  phone.sync(id);
  phone.write_card(*phone.repo().get(id), "Phone");
  phone.sync(id);
  laptop.write_card(research, "Laptop");
  laptop.sync(id);
  const auto titles = [&](Device& device) {
    std::vector<std::string> out;
    for (const auto& card : holder::card::CardRepo(device.db).list_all(id))
      out.push_back(card.title);
    std::ranges::sort(out);
    return out;
  };
  const auto address = [&](Device& device) {
    return *device.repo().get(id)->git_remote_url;
  };
  const auto noted = [&](Device& device, const std::string& at) {
    return device.listed(id).contains("address:" + at);
  };
  // As if the phone had it before it had this list.
  const auto forget_what_was_seen = [&](Device& device) {
    fs::remove(fs::path(device.home().root_path) / home::kSeenProjectsPath);
  };
  const std::vector<std::string> all{"Both", "Laptop", "Phone"};
  const auto gone = [](const std::string& path) {
    fs::rename(path, path + ".gone");
  };
  // Git on Windows takes a path with nothing there for a server named "C", so it looks offline.
  const auto needs_not_found = [] {
#ifdef _WIN32
    SKIP("A folder that is gone doesn't read as a missing repository on Windows");
#endif
  };

  SECTION("Both work") {
    // The list has the laptop's address again, as in the Home that was kept.
    laptop.sync(home_id);
    phone.sync(home_id);
    auto record = phone.listed(id);
    record["git_remote_url"] = one;
    phone.put(id, record);
    forget_what_was_seen(phone);
    phone.sync(id);
    CHECK(address(phone) == one);
    CHECK(titles(phone) == all);
    CHECK_FALSE(noted(phone, two));
    laptop.sync(id);
    CHECK(titles(laptop) == all);
  }

  SECTION("What was brought isn't sent yet") {
    auto record = laptop.listed(id);
    record["address:" + two] = true;
    laptop.put(id, record);
    const auto pulled = laptop.use([&] {
      return holder::sync::run_project_sync(
          laptop.db,
          &laptop.fts,
          laptop.git,
          id,
          {.pull = true, .push = false, .branch = "", .now = ++laptop.now}
      );
    });
    REQUIRE(pulled.succeeded());
    CHECK(address(laptop) == one);
    CHECK(titles(laptop) == all);
    // Without this device, nobody else would know where the phone's card is.
    CHECK(noted(laptop, two));

    laptop.now += 2 * 24 * 60 * 60;
    laptop.sync(id);
    CHECK(address(laptop) == one);
    CHECK_FALSE(noted(laptop, two));
  }

  SECTION("What changed at both is reported") {
    const auto first = laptop.write_card(research, "First");
    const auto second = laptop.write_card(research, "Second");
    laptop.sync(id);
    const auto write = [&](Device& device, const std::string& card, const std::string& text) {
      device.use([&] {
        holder::card::CardStore(device.db, &device.fts, nullptr, &device.git)
            .update_content(card, text, std::nullopt, ++device.now);
      });
    };
    // Each card is changed on both devices, and the phone's changes are at one address each.
    phone.set_remote(id, one);
    phone.sync(id);
    write(phone, first, "First by phone");
    phone.sync(id);
    phone.set_remote(id, two);
    write(phone, second, "Second by phone");
    phone.sync(id);
    write(laptop, first, "First by laptop");
    write(laptop, second, "Second by laptop");
    auto record = laptop.listed(id);
    record["address:" + two] = true;
    laptop.put(id, record);

    const auto result = laptop.sync(id);

    CHECK(address(laptop) == one);
    CHECK_FALSE(noted(laptop, two));
    CHECK(result.pull.conflicts_resolved == 2);
    CHECK(result.pull.changes.conflict_copy_ids.size() == 2);
    const auto recorded = laptop.use([&] {
      return holder::project::ProjectSyncRepo(laptop.db).get(id);
    });
    REQUIRE(recorded->last_pull_changes);
    CHECK(recorded->last_pull_changes->changes.conflict_copy_ids.size() == 2);
  }

  SECTION("The listed one is gone") {
    needs_not_found();
    auto record = phone.listed(id);
    record["git_remote_url"] = one;
    phone.put(id, record);
    forget_what_was_seen(phone);
    gone(one);
    phone.sync(id);
    CHECK(address(phone) == two);
    CHECK(phone.listed(id)["git_remote_url"] == two);
    // This device may just not be allowed to see it.
    CHECK(noted(phone, one));
    phone.sync(home_id);
    laptop.sync(home_id);
    CHECK(address(laptop) == two);
    laptop.sync(id);
    CHECK(titles(laptop) == all);
    // It works again, so another device gets what is there and comes back.
    fs::rename(one + ".gone", one);
    laptop.now += 2 * 24 * 60 * 60;
    laptop.sync(id);
    CHECK(address(laptop) == two);
    // The phone couldn't find it, and may not be the only one.
    CHECK(noted(laptop, one));
  }

  SECTION("Each device can only find its own") {
    needs_not_found();
    laptop.sync(home_id);
    phone.sync(home_id);
    auto record = phone.listed(id);
    record["git_remote_url"] = one;
    phone.put(id, record);
    forget_what_was_seen(phone);
    phone.sync(home_id);
    const auto home_commit = [&] {
      holder::git::GitRepo repo;
      repo.open_existing(laptop.home().root_path);
      return repo.head_oid();
    };
    std::optional<std::string> settled;
    for (int round = 0; round < 6; ++round) {
      for (auto* device : {&phone, &laptop}) {
        const auto& hidden = device == &phone ? one : two;
        device->now += 5 * 60;
        gone(hidden);
        device->sync(home_id);
        // One that has just followed the list finds its own again.
        device->sync(id);
        device->sync(home_id);
        fs::rename(hidden + ".gone", hidden);
      }
      if (round == 2) settled = home_commit();
    }
    CHECK(home_commit() == settled);
    CHECK(address(phone) == two);
    CHECK(address(laptop) == one);

    // A device that can see both brings the cards together, also those that are added later.
    Device both(dir, "both");
    phone.write_card(*phone.repo().get(id), "Later");
    phone.sync(id);
    auto shared_home = laptop.home();
    both.use([&] {
      holder::privacy::import_project_key(home_id, *shared_home.project_key_id, laptop.use([&] {
        return holder::privacy::export_project_key(home_id, *shared_home.project_key_id);
      }));
    });
    shared_home.root_path = (both.root / "projects" / "home").string();
    both.use([&] {
      both.git.open_or_init(shared_home.root_path);
      std::ofstream(fs::path(shared_home.root_path) / holder::project::kPendingRecoveryPath)
          .close();
      both.repo().create(shared_home);
    });
    both.sync(home_id);
    both.use([&] {
      home::make_home(both.git, shared_home);
    });
    both.settle();
    both.now = laptop.now;
    both.sync(id);
    both.sync(id);
    laptop.sync(id);
    phone.sync(id);
    const std::vector<std::string> with_later{"Both", "Laptop", "Later", "Phone"};
    CHECK(titles(both) == with_later);
    CHECK(titles(laptop) == with_later);
    CHECK(titles(phone) == with_later);
  }

  SECTION("The other one is gone") {
    auto record = phone.listed(id);
    record["git_remote_url"] = one;
    phone.put(id, record);
    forget_what_was_seen(phone);
    phone.write_card(*phone.repo().get(id), "Late");
    gone(two);
    phone.sync(id);
    CHECK(address(phone) == one);
    CHECK(noted(phone, two));
    laptop.sync(id);
    CHECK(titles(laptop) == std::vector<std::string>{"Both", "Laptop", "Late", "Phone"});
  }

  SECTION("Neither works") {
    auto record = phone.listed(id);
    record["git_remote_url"] = one;
    phone.put(id, record);
    forget_what_was_seen(phone);
    gone(one);
    gone(two);
    CHECK_FALSE(phone.use([&] {
      return holder::sync::run_project_sync(
                 phone.db,
                 &phone.fts,
                 phone.git,
                 id,
                 {.pull = true, .push = true, .branch = "", .now = ++phone.now}
      )
          .succeeded();
    }));
    CHECK(address(phone) == two);
    CHECK(phone.listed(id)["git_remote_url"] == one);
    CHECK(titles(phone) == std::vector<std::string>{"Both", "Phone"});
  }
}

// Written by Ian, who found that the address was forgotten here.
TEST_CASE("An address goes only once its cards are at the listed one", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto research = laptop.make("Research", world.server("one"));
  const auto id = research.project_id;
  laptop.write_card(research, "Both");
  laptop.sync(id);
  fs::copy(dir / "server" / "one.git", dir / "server" / "two.git", fs::copy_options::recursive);
  const auto one = world.server("one");
  const auto two = world.server("two");
  laptop.sync(home_id);
  world.open_home_on_phone();
  phone.set_remote(id, two);
  phone.sync(id);
  const auto card = phone.write_card(*phone.repo().get(id), "Phone");
  phone.sync(id);
  auto record = phone.listed(id);
  record["git_remote_url"] = one;
  phone.put(id, record);
  fs::remove(fs::path(phone.home().root_path) / home::kSeenProjectsPath);
  const auto writable = [&](bool yes) {
    std::vector<fs::path> all{one};
    for (const auto& entry : fs::recursive_directory_iterator(one))
      if (entry.is_directory()) all.push_back(entry.path());
    for (const auto& path : all)
      fs::permissions(
          path,
          fs::perms::owner_write,
          yes ? fs::perm_options::add : fs::perm_options::remove
      );
  };

  // The listed one can be read, but not written to.
  writable(false);
  const bool refuses = !std::ofstream(fs::path(one) / "probe").is_open();
  if (!refuses) {
    writable(true);
    SKIP("Folder permissions don't stop writing here, as on Windows or for root");
  }
  const auto result = phone.use([&] {
    return holder::sync::run_project_sync(
        phone.db,
        &phone.fts,
        phone.git,
        id,
        {.pull = true, .push = true, .branch = "", .now = ++phone.now}
    );
  });
  writable(true);
  CHECK(result.pull.status == holder::sync::PullPhaseStatus::Succeeded);
  CHECK_FALSE(result.succeeded());
  CHECK(phone.repo().get(id)->git_remote_url == one);
  CHECK(phone.listed(id).contains("address:" + two));

  phone.now += 2 * 24 * 60 * 60;
  phone.sync(id);
  CHECK_FALSE(phone.listed(id).contains("address:" + two));
  laptop.sync(id);
  CHECK(holder::card::CardRepo(laptop.db).get(card));
}

TEST_CASE("Two Homes with the same project keep every key and address", "[home][project-list]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const auto research = laptop.make("Research", world.server("one"));
  const auto id = research.project_id;
  laptop.write_card(research, "Both");
  laptop.sync(id);
  fs::copy(dir / "server" / "one.git", dir / "server" / "two.git", fs::copy_options::recursive);
  const auto two = world.server("two");
  laptop.sync(home_id);

  // The phone had a Home of its own, which knew the project elsewhere and by an older key too.
  phone.start();
  const auto old_home = phone.home();
  auto theirs = laptop.listed(id);
  const auto ours = theirs;
  theirs["git_remote_url"] = two;
  theirs["key:older"] = "secret";
  auto off_the_list = ours;
  off_the_list["removed_at"] = 5;
  laptop.put(id, off_the_list);
  phone.put(id, theirs);
  // It was never on this phone, which now takes up the laptop's Home.
  auto kept = laptop.home();
  const auto key = laptop.use([&] {
    return holder::privacy::export_project_key(kept.project_id, *kept.project_key_id);
  });
  laptop.sync(home_id);
  kept.root_path = (phone.root / "projects" / "kept").string();
  phone.use([&] {
    holder::privacy::import_project_key(kept.project_id, *kept.project_key_id, key);
    phone.git.open_or_init(kept.root_path);
    std::ofstream(fs::path(kept.root_path) / holder::project::kPendingRecoveryPath).close();
    phone.repo().create(kept);
  });
  phone.sync(home_id);
  phone.use([&] {
    const auto lock = home::hold_project_list();
    home::make_home(phone.git, kept);
    home::carry_over_project_list(phone.db, phone.git, old_home, kept, ++phone.now);
    phone.repo().remove(old_home.project_id);
  });
  auto merged = phone.listed(id);
  CHECK(merged["git_remote_url"] == ours["git_remote_url"]);
  CHECK(merged["key:older"] == "secret");
  CHECK(merged.contains("address:" + two));
  // One of the two still wanted it.
  CHECK_FALSE(merged.contains("removed_at"));

  // It opens at the listed address, and then brings what is at the other.
  {
    Device other(dir, "other");
    other.use([&] {
      holder::privacy::import_project_key(
          id,
          *research.project_key_id,
          ours["key:" + *research.project_key_id]
      );
      auto project = research;
      project.root_path = (other.root / "projects" / "research").string();
      project.git_remote_url = two;
      other.git.open_or_init(project.root_path);
      std::ofstream(fs::path(project.root_path) / holder::project::kPendingRecoveryPath).close();
      other.repo().create(project);
    });
    other.sync(id);
    other.write_card(*other.repo().get(id), "Only there");
    other.sync(id);
  }
  phone.settle();
  REQUIRE(phone.repo().get(id));
  phone.sync(id);
  CHECK(*phone.repo().get(id)->git_remote_url == world.server("one"));
  CHECK(holder::card::CardRepo(phone.db).list_all(id).size() == 2);
  CHECK_FALSE(phone.listed(id).contains("address:" + two));
  laptop.sync(id);
  CHECK(holder::card::CardRepo(laptop.db).list_all(id).size() == 2);
}

TEST_CASE("Two ways to reach one repository are both kept", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research", "https://alice:secret@example.com/alice/research");
  laptop.settle();
  CHECK(
      laptop.listed(project.project_id)["git_remote_url"] == "https://example.com/alice/research"
  );
  // The one last chosen is what a new device is given.
  const std::string ssh = "git@example.com:alice/research.git";
  laptop.set_remote(project.project_id, ssh);
  auto changes = laptop.settle();
  CHECK(changes.recorded == 1);
  CHECK(changes.moved == 0);
  CHECK(laptop.listed(project.project_id)["git_remote_url"] == ssh);

  // A device that connects the other way goes on doing so.
  auto record = laptop.listed(project.project_id);
  record["git_remote_url"] = "https://example.com/alice/research";
  laptop.put(project.project_id, record);
  changes = laptop.settle();
  CHECK(changes.recorded == 0);
  CHECK(changes.moved == 0);
  CHECK(laptop.repo().get(project.project_id)->git_remote_url == ssh);
}

TEST_CASE("A corrected address reaches the list and the other devices", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto project = laptop.make("Research", "http://nas.example:3000/alice/notes.git");
  laptop.settle();
  for (const std::string corrected :
       {"https://nas.example/alice/notes.git",
        "ssh://git@nas.example:22/alice/notes.git",
        "ssh://git@nas.example:2222/alice/notes.git"}) {
    laptop.set_remote(project.project_id, corrected);
    CHECK(laptop.settle().recorded == 1);
    CHECK(laptop.listed(project.project_id)["git_remote_url"] == corrected);
  }
  // As if another device had moved it to another port.
  auto record = laptop.listed(project.project_id);
  const std::string moved = "ssh://git@nas.example:2200/alice/notes.git";
  record["git_remote_url"] = moved;
  laptop.put(project.project_id, record);
  CHECK(laptop.settle().moved == 1);
  CHECK(laptop.repo().get(project.project_id)->git_remote_url == moved);
}

TEST_CASE("A project that can't sync yet survives losing the database", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto id = std::string("aaaaaaaa-0000-4000-8000-000000000001");
  laptop.put(
      id,
      {{"project_id", id},
       {"name", "Far away"},
       {"privacy_mode", "plain"},
       {"id_scheme", "uuid7"},
       {"git_remote_url", (world.dir / "nowhere.git").string()},
       {"updated_at", 1}}
  );
  CHECK(laptop.settle().opened == 1);
  const auto opened = *laptop.repo().get(id);
  const auto card = laptop.write_card(opened, "Written while waiting");

  const auto rebuild = [&] {
    holder::platform::DatabaseRebuildRequest request;
    request.database_path = laptop.root / "holder.db";
    request.backup_root = laptop.root / "backups";
    std::ifstream schema(SCHEMA_SQL_PATH);
    request.schema_sql = {std::istreambuf_iterator<char>(schema), std::istreambuf_iterator<char>()};
    request.expected_schema_version = holder::platform::Migrations::latest_schema_version;
    request.durable_ownership_ready = true;
    for (const auto& entry : fs::directory_iterator(laptop.root / "projects"))
      request.project_roots.push_back(entry.path());
    laptop.use([&] {
      return holder::platform::rebuild_database_projection(request);
    });
    laptop.db.open(request.database_path);
  };
  const auto back_in_its_folder = [&] {
    CHECK_FALSE(laptop.repo().get(id));
    CHECK(laptop.settle().opened == 1);
    // The same folder, though on a Mac the temporary one has two names.
    CHECK(fs::equivalent(laptop.repo().get(id)->root_path, opened.root_path));
    CHECK(laptop.use([&] {
      return holder::card::CardStore(laptop.db, &laptop.fts, nullptr, &laptop.git).get(card)->title;
    }) == "Written while waiting");
  };
  SECTION("The database is damaged") {
    laptop.db.close();
    for (const char* file : {"holder.db", "holder.db-wal", "holder.db-shm"})
      fs::remove(laptop.root / file);
    rebuild();
    CHECK(laptop.home().project_id == world.home_id);
    back_in_its_folder();
  }
  SECTION("The database is rebuilt for another reason") {
    laptop.db.close();
    rebuild();
    back_in_its_folder();
  }
  SECTION("Opening it was interrupted before it was stored") {
    laptop.repo().remove(id);
    fs::remove(fs::path(laptop.home().root_path) / home::kSeenProjectsPath);
    back_in_its_folder();
  }
  SECTION("The list is settled while it is being taken off this device") {
    // Both sides use the test's own keys, so those are set once around the two threads.
    laptop.use([&] {
      auto list_lock = home::project_is_removed(laptop.db, id);
      auto opened_again = std::async(std::launch::async, [&] {
        return home::settle_project_list(laptop.db, laptop.git, 100).opened;
      });
      CHECK(opened_again.wait_for(std::chrono::milliseconds(200)) == std::future_status::timeout);
      laptop.repo().remove(id);
      list_lock.unlock();
      CHECK(opened_again.get() == 0);
    });
    CHECK(laptop.settle().opened == 0);
    CHECK_FALSE(laptop.repo().get(id));
  }
  SECTION("It was taken off this device") {
    laptop.remove(id);
    CHECK(laptop.settle().opened == 0);
    CHECK_FALSE(laptop.repo().get(id));
  }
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

TEST_CASE("A missing key comes back from Home, and no other is touched", "[home][project-list]") {
  World world;
  auto& laptop = world.laptop;
  const auto garden = laptop.make("Garden");
  const auto work = laptop.make("Work");
  laptop.make("Notes", "", false);
  CHECK(laptop.settle().unlocked == 0);
  const auto key = [&](const Project& project) {
    return laptop.use([&] {
      return holder::privacy::export_project_key(project.project_id, *project.project_key_id);
    });
  };
  const auto gardens = key(garden);
  const auto other = key(laptop.home());

  // Work's key here isn't the one Home has. Garden has lost its own.
  laptop.use([&] {
    holder::privacy::import_project_key(work.project_id, *work.project_key_id, other);
  });
  std::size_t lost = 0;
  for (const auto& file : fs::recursive_directory_iterator(laptop.root / "keys")) {
    std::ifstream input(file.path());
    std::string text;
    if (file.is_regular_file() && std::getline(input, text) && text == gardens) {
      input.close();
      lost += fs::remove(file.path());
      break;
    }
  }
  REQUIRE(lost == 1);
  REQUIRE_THROWS(key(garden));

  const auto changes = laptop.settle();
  CHECK(changes.unlocked == 1);
  CHECK(changes.recorded == 0);
  CHECK(key(garden) == gardens);
  CHECK(key(work) == other);
  CHECK(laptop.settle().unlocked == 0);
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
  CHECK(same_repository("git@github.com:alice/notes.git", "ssh://git@github.com/alice/notes"));
  CHECK(same_repository("https://nas:443/alice/notes", "https://nas/alice/notes"));
  // Another port or protocol is another server, unless one of them is SSH.
  CHECK_FALSE(same_repository("ssh://git@nas:22/alice/notes", "ssh://git@nas:2222/alice/notes"));
  CHECK_FALSE(same_repository("http://nas:3000/alice/notes", "https://nas/alice/notes"));
  CHECK(same_repository("http://nas:3000/alice/notes", "ssh://git@nas:2222/alice/notes"));
  CHECK_FALSE(same_repository(https, "git@github.com:bob/notes.git"));
  CHECK_FALSE(same_repository(https, "https://gitlab.com/alice/notes.git"));
  CHECK(same_repository("/srv/notes.git", "/srv/notes.git"));
  CHECK_FALSE(same_repository("/srv/notes.git", "/srv/other.git"));
  CHECK_FALSE(same_repository("C:/notes.git", "D:/notes.git"));
}

namespace {

const std::string kOldKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";
const std::string kNewKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";
using Keys = std::vector<std::string>;

} // namespace

TEST_CASE("Home passes on the servers its person trusts", "[home][project-list][ssh-trust]") {
  World world;
  auto& [dir, laptop, phone, home_id] = world;
  const std::string host = "git.example.com";
  const auto address = "ssh://git@" + host + ":2222/alice/research.git";
  const auto trust = [&](Device& device, const std::string& key) {
    holder::git::trust_server(device.known_hosts(), {host, 2222, key});
  };
  const auto trusted_elsewhere = [&](Device& device, const std::string& key) {
    return device.use([&] {
      return home::trusted_on_another_device(device.db, {host, 2222, key});
    });
  };
  const auto project = laptop.make("Research", address);
  trust(laptop, kOldKey);

  SECTION("A device that doesn't know the server trusts it without asking") {
    laptop.sync(home_id);
    fs::create_directories(phone.known_hosts().parent_path());
    std::ofstream(phone.known_hosts()) << "other.example " << kNewKey; // No last newline.
    world.open_home_on_phone();
    REQUIRE(phone.repo().get(project.project_id));
    CHECK(phone.keys_of(host, 2222) == Keys{kOldKey});
    CHECK(phone.keys_of("other.example") == Keys{kNewKey});
    CHECK(phone.keys_of(host).empty()); // Another port is another server.
    CHECK(phone.settle().recorded == 0);
    CHECK(laptop.settle().recorded == 0);

    // The server changes its key, and that is accepted on the laptop.
    trust(laptop, kNewKey);
    CHECK_FALSE(trusted_elsewhere(phone, kNewKey));
    CHECK(laptop.settle().recorded == 1);
    laptop.sync(home_id);
    phone.sync(home_id);
    CHECK(phone.keys_of(host, 2222) == Keys{kOldKey});
    CHECK(trusted_elsewhere(phone, kNewKey));
    CHECK_FALSE(trusted_elsewhere(phone, kOldKey));
    // The phone is behind, and doesn't put the old key back.
    CHECK(phone.settle().recorded == 0);

    trust(phone, kNewKey);
    CHECK(phone.settle().recorded == 0);
    CHECK(laptop.settle().recorded == 0);
  }
  SECTION("A key that was removed here doesn't come back") {
    laptop.settle();
    std::ofstream(laptop.known_hosts(), std::ios::trunc).close();
    for (int i = 0; i < 2; ++i)
      CHECK(laptop.settle().recorded == 0);
    CHECK(laptop.keys_of(host, 2222).empty());
    // Nor with another project on the same server.
    const std::string id = "aaaaaaaa-0000-4000-8000-000000000002";
    auto record = laptop.listed(project.project_id);
    record["project_id"] = id;
    record["privacy_mode"] = "plain";
    laptop.put(id, record);
    CHECK(laptop.settle().opened == 1);
    CHECK(laptop.keys_of(host, 2222).empty());

    trust(laptop, kNewKey);
    CHECK(laptop.settle().recorded == 2);
    CHECK(laptop.listed(project.project_id)["server"]["keys"] == nlohmann::json(Keys{kNewKey}));
  }
  SECTION("A key only this device trusted isn't said to be trusted on another") {
    laptop.settle();
    CHECK_FALSE(trusted_elsewhere(laptop, kOldKey));
    std::ofstream(laptop.known_hosts(), std::ios::trunc).close();
    laptop.settle();
    CHECK_FALSE(trusted_elsewhere(laptop, kOldKey));
  }
  SECTION("New keys reach Home later when saving to it fails") {
    const auto other = laptop.make("Second", "ssh://git@" + host + ":2222/alice/second.git");
    laptop.settle();
    trust(laptop, kNewKey);
    const auto lock = fs::path(laptop.home().root_path) / ".git" / "index.lock";
    std::ofstream(lock).close();
    CHECK(laptop.settle().recorded == 0);
    fs::remove(lock);
    laptop.settle();
    for (const auto& id : {project.project_id, other.project_id})
      CHECK(laptop.listed(id)["server"]["keys"] == nlohmann::json(Keys{kNewKey}));
    CHECK(laptop.settle().recorded == 0);
    laptop.sync(home_id);
    world.open_home_on_phone();
    CHECK(phone.keys_of(host, 2222) == Keys{kNewKey});
  }
  SECTION("New keys reach Home once a project that was locked can be read") {
    const auto other = laptop.make("Second", "ssh://git@" + host + ":2222/alice/second.git");
    laptop.settle();
    // Its key is gone, from Home too, and the database was made again without it.
    auto record = laptop.listed(project.project_id);
    record.erase("key:" + *project.project_key_id);
    laptop.put(project.project_id, record);
    const auto key = laptop.root / "keys" / (*project.project_key_id + ".key");
    fs::rename(key, laptop.root / "taken.key");
    const auto root = laptop.repo().get(project.project_id)->root_path;
    laptop.repo().update_name(project.project_id, "Makeshift", ++laptop.now);
    holder::project::mark_unread(root);

    trust(laptop, kNewKey);
    CHECK(laptop.settle().recorded == 1);
    CHECK(laptop.listed(other.project_id)["server"]["keys"] == nlohmann::json(Keys{kNewKey}));
    CHECK(laptop.listed(project.project_id) == record);

    fs::rename(laptop.root / "taken.key", key);
    CHECK(laptop.settle().recorded == 1);
    CHECK(laptop.listed(project.project_id)["server"]["keys"] == nlohmann::json(Keys{kNewKey}));
    CHECK(laptop.listed(project.project_id)["name"] == "Research");
    CHECK(laptop.settle().recorded == 0);
  }
  SECTION("New keys still reach Home when they are missing for a while after that") {
    laptop.settle();
    trust(laptop, kNewKey);
    const auto lock = fs::path(laptop.home().root_path) / ".git" / "index.lock";
    std::ofstream(lock).close();
    CHECK(laptop.settle().recorded == 0);
    fs::remove(lock);
    const auto away = laptop.known_hosts().parent_path() / "away";
    fs::rename(laptop.known_hosts(), away);
    SECTION("Removed") { CHECK(laptop.settle().recorded == 0); }
#ifndef _WIN32
    SECTION("Unreadable") {
      std::ofstream(laptop.known_hosts()).close();
      fs::permissions(laptop.known_hosts(), fs::perms::none);
      if (std::ifstream(laptop.known_hosts()).is_open()) SKIP("this user can read any file");
      CHECK(laptop.settle().recorded == 0);
      fs::remove(laptop.known_hosts());
    }
#endif
    CHECK(laptop.listed(project.project_id)["server"]["keys"] == nlohmann::json(Keys{kOldKey}));
    fs::rename(away, laptop.known_hosts());
    CHECK(laptop.settle().recorded == 1);
    CHECK(laptop.listed(project.project_id)["server"]["keys"] == nlohmann::json(Keys{kNewKey}));
    CHECK(laptop.settle().recorded == 0);
  }
#ifndef _WIN32
  SECTION("Servers that can't be read don't hold up a project") {
    const auto unreadable = [](Device& device) {
      fs::create_directories(device.known_hosts().parent_path());
      std::ofstream(device.known_hosts(), std::ios::app).close();
      fs::permissions(device.known_hosts(), fs::perms::none);
      return !std::ifstream(device.known_hosts()).is_open();
    };
    if (!unreadable(laptop) || !unreadable(phone)) SKIP("this user can read any file");
    laptop.sync(home_id);
    CHECK_FALSE(laptop.listed(project.project_id).contains("server"));
    world.open_home_on_phone();
    CHECK(phone.repo().get(project.project_id));
    fs::permissions(laptop.known_hosts(), fs::perms::owner_read | fs::perms::owner_write);
    CHECK(laptop.settle().recorded == 1);
  }
#endif
  SECTION("A device whose own list says anything about the server is left to ask") {
    laptop.sync(home_id);
    const std::string line = GENERATE(
        "@revoked [git.example.com]:2222 " + kOldKey,
        "@revoked git.example.com " + kOldKey,
        "@revoked * " + kOldKey,
        "@cert-authority *.example.com " + kNewKey,
        "[*.example.com]:2222 " + kNewKey,
        "other.example,[GIT.example.co?]:* " + kNewKey
    );
    CAPTURE(line);
    fs::create_directories(phone.known_hosts().parent_path());
    // Without Windows line endings, to compare it.
    std::ofstream(phone.known_hosts(), std::ios::binary) << line << "\n";
    world.open_home_on_phone();
    CHECK(phone.repo().get(project.project_id));
    CHECK(phone.keys_of(host, 2222).empty());
    CHECK(holder::core::RealFs().read_file(phone.known_hosts()) == line + "\n");
  }
  SECTION("Lines about other servers don't stop it") {
    laptop.sync(home_id);
    const std::string lines = "git.example.com " + kNewKey + "\n[*.example.org]:2222 " + kNewKey +
                              "\n@revoked [git.example.com]:2223 " + kOldKey + "\n# @revoked * x\n";
    fs::create_directories(phone.known_hosts().parent_path());
    std::ofstream(phone.known_hosts()) << lines;
    world.open_home_on_phone();
    CHECK(phone.keys_of(host, 2222) == Keys{kOldKey});
  }
  SECTION("A device that knew the server by another key keeps it") {
    laptop.sync(home_id);
    trust(phone, kNewKey);
    world.open_home_on_phone();
    CHECK(phone.keys_of(host, 2222) == Keys{kNewKey});
    CHECK(phone.settle().recorded == 0);
    CHECK(phone.listed(project.project_id)["server"]["keys"] == nlohmann::json(Keys{kOldKey}));
  }
  SECTION("Only for the server the project is on, and only whole keys") {
    laptop.settle();
    auto record = laptop.listed(project.project_id);
    std::string id = "aaaaaaaa-0000-4000-8000-000000000003";
    const auto open_on_phone = [&] {
      record["project_id"] = id;
      record["privacy_mode"] = "plain";
      laptop.put(id, record);
      laptop.sync(home_id);
      world.open_home_on_phone();
      CHECK(phone.repo().get(id));
    };
    laptop.remove(project.project_id);
    laptop.use([&] {
      home::remove_home_record(
          laptop.git,
          laptop.home(),
          home::kProjectRecords,
          project.project_id
      );
    });
    SECTION("Another server's") { record["server"]["host"] = "evil.example"; }
    SECTION("A broken key") {
      record["server"]["keys"] = {kOldKey, kNewKey + "\nevil.example " + kNewKey};
    }
    SECTION("Not even a record of a server") { record["server"] = "nonsense"; }
    SECTION("GitHub's") {
      record["git_remote_url"] = "git@github.com:alice/research.git";
      record["server"] = {{"host", "github.com"}, {"port", 22}, {"keys", {kOldKey}}};
    }
    open_on_phone();
    CHECK_FALSE(fs::exists(phone.known_hosts()));
  }
  SECTION("GitHub's keys aren't listed") {
    const auto hub = laptop.make("Shared", "git@github.com:alice/shared.git");
    holder::git::trust_server(laptop.known_hosts(), {"github.com", 22, kNewKey});
    laptop.settle();
    CHECK_FALSE(laptop.listed(hub.project_id).contains("server"));
  }
}
