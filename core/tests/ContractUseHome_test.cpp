// "I already use Holder": a new device takes on the Home its person already has.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace contract = holder::contract;

// Each has its own keyring, so what it can open is what it was given.
struct Device {
  fs::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string first_home;

  template <class Body> auto use(const Body& body) {
    holder::test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string());
    return body();
  }

  explicit Device(const fs::path& at)
      : root(at),
        db((fs::create_directories(at / "keys"),
            holder::test::open_db_with_schema(at / "holder.db"))) {
    context.projects_root = root / "projects";
    context.registry_path = root / "projects.json";
    first_home = use([&] {
      return contract::ensure_home_project(context).project->project_id;
    });
  }

  std::optional<holder::model::Project> stored(const std::string& id) {
    return holder::project::ProjectRepo(db).get(id);
  }

  contract::Project make(const std::string& name, std::optional<std::string> remote = {}) {
    return use([&] {
      contract::NewProject request;
      request.name = name;
      request.git_remote_url = std::move(remote);
      return contract::create_project(context, request);
    });
  }

  contract::Card write(const std::string& project_id, const std::string& title) {
    return use([&] {
      contract::NewCard card;
      card.title = title;
      return contract::create_card(context, project_id, card);
    });
  }

  void push(const std::string& project_id) {
    use([&] {
      const auto synced = holder::sync::run_project_sync(
          db,
          &fts,
          git,
          project_id,
          {.pull = false, .push = true, .branch = "", .now = 5}
      );
      REQUIRE(synced.succeeded());
    });
  }

  // What the recovery key screen exports, and what opening it on another device does.
  std::string file_of(const std::string& project_id) {
    return use([&] {
      contract::RecoveryTokenExportRequest request;
      request.pin = "123456";
      request.purpose = contract::RecoveryTokenExportRequestPurpose::Recover;
      return contract::export_project_recovery_token(context, project_id, request).recovery_token;
    });
  }

  contract::RecoveryTokenGlobalImportResult open(const std::string& file) {
    return use([&] {
      return contract::import_recovery_token_global(
          context,
          {.pin = "123456", .recovery_token = file}
      );
    });
  }

  contract::Project use_as_home(const std::string& project_id) {
    return use([&] {
      return contract::use_project_as_home(context, project_id);
    });
  }

  bool is_home(const std::string& project_id) {
    return use([&] {
      return holder::home::is_home(*stored(project_id));
    });
  }

  contract::CardListItem welcome() {
    return use([&] {
      return contract::list_cards(
                 context,
                 first_home,
                 std::nullopt,
                 std::nullopt,
                 contract::ListCardsOrder::SortKeyAsc,
                 10,
                 std::nullopt,
                 false,
                 false
      )
          .items.at(0);
    });
  }

  std::vector<std::string> listed() {
    return use([&] {
      std::vector<std::string> out;
      const auto projects = holder::project::ProjectRepo(db).list();
      const auto home = std::ranges::find_if(projects, holder::home::is_home);
      for (const auto& record :
           holder::home::list_home_records(*home, holder::home::kProjectRecords).records)
        out.push_back(record.id);
      return out;
    });
  }
};

struct World {
  fs::path dir = holder::test::make_temp_dir();
  Device laptop{dir / "laptop"};
  Device phone{dir / "phone"};

  std::string server(const std::string& name) {
    const auto path = (dir / "server" / (name + ".git")).string();
    fs::create_directories(path);
    git_repository* made = nullptr;
    git_libgit2_init();
    REQUIRE(git_repository_init(&made, path.c_str(), 1) == 0);
    git_repository_free(made);
    git_libgit2_shutdown();
    return path;
  }

  // The laptop's Home, on a server.
  std::string synced_home() {
    laptop.use([&] {
      contract::ProjectUpdate update;
      update.git_remote_url = server("home");
      contract::update_project(laptop.context, laptop.first_home, update);
    });
    laptop.push(laptop.first_home);
    return laptop.first_home;
  }
};

} // namespace

TEST_CASE(
    "The Home a person already has takes the place of an unused one",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto garden = laptop.make("Garden", world.server("garden"));
  laptop.write(garden.project_id, "Tomatoes");
  laptop.push(garden.project_id);
  const auto home = world.synced_home();
  // Holder was already in use here, a little.
  const auto photos = phone.make("Photos");
  const auto me = phone.use([&] {
    const auto person = contract::create_identity(phone.context, photos.project_id);
    return contract::set_my_identity(
        phone.context,
        photos.project_id,
        {std::nullopt, person.identity_id}
    );
  });
  const auto taken_off = phone.make("Old notes", world.server("old"));
  phone.use([&] {
    contract::delete_project(phone.context, taken_off.project_id);
  });
  const auto unused = *phone.stored(phone.first_home);

  REQUIRE(
      phone.open(laptop.file_of(home)).pull_status ==
      contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded
  );
  // Opening it isn't enough: a file from somebody else would do the same.
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));

  CHECK(phone.use_as_home(home).project_id == home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
  CHECK_FALSE(fs::exists(unused.root_path));
  // The laptop's project follows, and the phone's are in the list for the laptop.
  CHECK(phone.stored(garden.project_id));
  CHECK(phone.stored(photos.project_id));
  phone.use([&] {
    CHECK(
        contract::get_my_identity(phone.context, photos.project_id).identity_id == me.identity_id
    );
  });
  auto listed = phone.listed();
  for (const auto& id : {garden.project_id, photos.project_id, taken_off.project_id})
    CHECK(std::ranges::count(listed, id) == 1);
  CHECK(std::ranges::count(listed, phone.first_home) == 0);
  // What was taken off stays off.
  CHECK_FALSE(phone.stored(taken_off.project_id));
  const auto roots = holder::core::ProjectRegistry(phone.context.registry_path).roots();
  CHECK(std::ranges::all_of(roots, [](const fs::path& root) {
    return fs::exists(root);
  }));

  // Again, and at the next start, nothing changes.
  CHECK(phone.use_as_home(home).project_id == home);
  phone.use([&] {
    CHECK_FALSE(contract::ensure_home_project(phone.context).project);
  });
  CHECK(phone.is_home(home));
  CHECK(phone.listed() == listed);
}

TEST_CASE(
    "A welcome card in the Trash doesn't make a Home used",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.use([&] {
    contract::trash_card(
        phone.context,
        phone.first_home,
        phone.welcome().card_id,
        contract::TrashCardChildren::Promote
    );
  });
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
}

TEST_CASE(
    "Files a system leaves behind don't make a Home used",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const fs::path root = phone.stored(phone.first_home)->root_path;
  std::ofstream(root / ".DS_Store") << "x";
  std::ofstream(root / "cards" / ".DS_Store") << "x";
  std::ofstream(root / "desktop.ini") << "x";
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(fs::exists(root));
}

TEST_CASE("Sharing a project leaves my choice at home", "[contract][projects][home][use-home]") {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto id = laptop.make("Garden", world.server("garden")).project_id;
  const auto alice = laptop.use([&] {
    const auto person = contract::create_identity(laptop.context, id);
    return contract::set_my_identity(laptop.context, id, {std::nullopt, person.identity_id});
  });
  laptop.push(id);
  // Another person's device can see the same ordinary person without Alice's preference.
  phone.open(laptop.file_of(id));
  phone.use([&] {
    CHECK(
        contract::get_identity(phone.context, id, *alice.identity_id).identity_id ==
        alice.identity_id
    );
    CHECK_FALSE(contract::get_my_identity(phone.context, id).identity_id);
    const auto bob = contract::create_identity(phone.context, id);
    contract::set_my_identity(phone.context, id, {std::nullopt, bob.identity_id});
  });
  laptop.use([&] {
    CHECK(contract::get_my_identity(laptop.context, id).identity_id == alice.identity_id);
  });
}

TEST_CASE("Doing it again finishes one that was stopped", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const auto taken_off = phone.make("Old notes", world.server("old"));
  phone.use([&] {
    contract::delete_project(phone.context, taken_off.project_id);
  });
  phone.open(world.laptop.file_of(home));
  // Stopped with both of them Home.
  phone.use([&] {
    holder::home::make_home(phone.git, *phone.stored(home));
  });
  SECTION("At once") {}
  SECTION("After a restart, which keeps one of them") {
    phone.use([&] {
      contract::ensure_home_project(phone.context);
    });
  }
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
  const auto listed = phone.listed();
  CHECK(std::ranges::count(listed, taken_off.project_id) == 1);
  CHECK_FALSE(phone.stored(taken_off.project_id));
}

TEST_CASE(
    "A file from a Home that didn't sync yet doesn't get in the way of a later one",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  // What the apps do: it can't be used, so it is taken off again.
  const auto early = phone.open(world.laptop.file_of(world.laptop.first_home));
  CHECK_FALSE(early.remote_hint_present);
  CHECK(early.project_created);
  phone.use([&] {
    contract::delete_project(phone.context, early.project_id);
  });
  const auto home = world.synced_home();
  CHECK(
      phone.open(world.laptop.file_of(home)).pull_status ==
      contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded
  );
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
}

TEST_CASE("A Home that was used is never replaced", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const auto welcome = phone.welcome();
  const auto own = *phone.stored(phone.first_home);
  SECTION("A card was written") { phone.write(phone.first_home, "Mine"); }
  SECTION("The welcome card was changed") {
    phone.use([&] {
      contract::CardUpdate update;
      update.content = "# Welcome to Holder\n\nMilk";
      update.overwrite = true;
      contract::update_card(phone.context, phone.first_home, welcome.card_id, update);
    });
  }
  SECTION("The welcome card was given a date") {
    phone.use([&] {
      contract::NewMilestone milestone;
      milestone.description = "Mum's birthday";
      contract::add_card_milestone(phone.context, phone.first_home, welcome.card_id, milestone);
    });
  }
  SECTION("The welcome card was given a tag") {
    phone.use([&] {
      contract::add_card_tag(phone.context, phone.first_home, welcome.card_id, "mine");
    });
  }
  SECTION("The welcome card was given another title") {
    phone.use([&] {
      contract::CardUpdate update;
      update.title = "Start here";
      update.overwrite = true;
      contract::update_card(phone.context, phone.first_home, welcome.card_id, update);
    });
  }
  SECTION("The welcome card has a field Holder doesn't know") {
    phone.use([&] {
      const auto card = *holder::card::CardRepo(phone.db).get(welcome.card_id);
      const auto file = fs::path(own.root_path) / card.rel_path;
      auto text = holder::privacy::decrypt_project_blob(
          own.project_id,
          *own.project_key_id,
          holder::core::RealFs().read_file(file)
      );
      text.insert(text.find('\n') + 1, "mood: hopeful\n");
      holder::core::RealFs().write_file(
          file,
          holder::privacy::encrypt_project_blob(own.project_id, *own.project_key_id, text)
      );
    });
  }
  SECTION("Something Holder doesn't know was put in it") {
    std::ofstream(fs::path(own.root_path) / "notes.txt") << "mine";
  }
  SECTION("It syncs") {
    phone.use([&] {
      contract::ProjectUpdate update;
      update.git_remote_url = world.server("phone-home");
      contract::update_project(phone.context, phone.first_home, update);
    });
  }
  phone.open(world.laptop.file_of(home));
  CHECK_THROWS_AS(phone.use_as_home(home), contract::Conflict);
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));
  CHECK(fs::exists(own.root_path));
  CHECK(phone.stored(home));
}

TEST_CASE(
    "A switch that fails leaves this device's Home as it was",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.open(world.laptop.file_of(home));
  const fs::path own = phone.stored(phone.first_home)->root_path;
  const auto known = [&] {
    const auto roots = holder::core::ProjectRegistry(phone.context.registry_path).roots();
    return std::ranges::any_of(roots, [&](const fs::path& root) {
      return fs::exists(root) && fs::equivalent(root, own);
    });
  };
  REQUIRE(known());
  phone.db.exec(
      "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
  );
  CHECK_THROWS(phone.use_as_home(home));
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));
  CHECK(fs::exists(own));
  CHECK(known());
  phone.db.exec("DROP TRIGGER stuck;");
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(fs::exists(own));
}

TEST_CASE("Only a Home that has arrived can be used", "[contract][projects][home][use-home]") {
  World world;
  auto& [dir, laptop, phone] = world;
  CHECK_THROWS_AS(phone.use_as_home("unknown"), contract::NotFound);
  const auto garden = phone.make("Garden");
  CHECK_THROWS_AS(phone.use_as_home(garden.project_id), contract::InvalidArgument);

  const auto home = world.synced_home();
  const auto file = laptop.file_of(home);
  fs::rename(dir / "server" / "home.git", dir / "server" / "away.git");
  phone.open(file);
  CHECK_THROWS_AS(phone.use_as_home(home), contract::Conflict);
  CHECK(phone.is_home(phone.first_home));

  // Opening the file again once the server is back finishes it.
  fs::rename(dir / "server" / "away.git", dir / "server" / "home.git");
  phone.open(file);
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
}

TEST_CASE("A device without a Home takes one on", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  // As a device from before there was a Home, whose project of that name may be shared.
  fs::remove(
      fs::path(phone.stored(phone.first_home)->root_path) / holder::home::kThisDevicesHomePath
  );
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK(phone.stored(phone.first_home));
}

TEST_CASE("This device's Home can't be deleted", "[contract][home]") {
  World world;
  auto& laptop = world.laptop;
  const auto home = laptop.first_home;
  const auto refused = [&] {
    laptop.use([&] {
      REQUIRE_THROWS_AS(contract::delete_project(laptop.context, home), contract::Conflict);
    });
    REQUIRE(laptop.stored(home));
    REQUIRE(laptop.is_home(home));
  };
  SECTION("as the only project") { refused(); }
  SECTION("beside others, which can be") {
    const auto garden = laptop.make("Garden");
    refused();
    REQUIRE(laptop.listed().size() == 1);
    laptop.use([&] {
      contract::delete_project(laptop.context, garden.project_id);
    });
    REQUIRE_FALSE(laptop.stored(garden.project_id));
  }
}

TEST_CASE("A Home can't be renamed", "[contract][home]") {
  World world;
  const auto home = world.synced_home();
  const auto rename = [](Device& device, const std::string& id, const std::string& name) {
    return device.use([&] {
      contract::ProjectUpdate update;
      update.name = name;
      return contract::update_project(device.context, id, update).name;
    });
  };
  auto& laptop = world.laptop;
  REQUIRE_THROWS_AS(rename(laptop, home, "Zeth"), contract::Conflict);
  REQUIRE(laptop.stored(home)->name == contract::HOME_PROJECT_NAME);
  // Its other settings still change: this Home got its remote that way.
  REQUIRE(laptop.stored(home)->git_remote_url);
  REQUIRE(rename(laptop, laptop.make("Garden").project_id, "Plants") == "Plants");

  // One from another device, before it is chosen here.
  auto& phone = world.phone;
  phone.open(laptop.file_of(home));
  REQUIRE_THROWS_AS(rename(phone, home, "Zeth"), contract::Conflict);

  // One that got another name before this rule can go back.
  holder::project::ProjectRepo(laptop.db).update_name(home, "My things", 5);
  REQUIRE_THROWS_AS(rename(laptop, home, "Zeth"), contract::Conflict);
  REQUIRE(rename(laptop, home, "Home") == "Home");
}

TEST_CASE("Another device's Home can be taken off again", "[contract][home]") {
  World world;
  const auto home = world.synced_home();
  auto& phone = world.phone;
  phone.open(world.laptop.file_of(home));
  REQUIRE_FALSE(phone.is_home(home));
  phone.use([&] {
    contract::delete_project(phone.context, home);
  });
  REQUIRE_FALSE(phone.stored(home));
  REQUIRE(phone.is_home(phone.first_home));
}
