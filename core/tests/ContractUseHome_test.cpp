// "I already use Holder": a new device takes on the Home its person already has.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardFrontMatter.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "git/InterruptedPull.h"
#include "git/RemoteGit.h"
#include "git/RepoLocks.h"
#include "home/FollowHome.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/MergeHome.h"
#include "home/ProjectList.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "model/Resource.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Fs.h"
#include "privacy/PlatformKeyring.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <holder/holder_api.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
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
    context.data_dir = root / "data";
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
      request.pin = "velvet badger lantern";
      request.purpose = contract::RecoveryTokenExportRequestPurpose::Recover;
      return contract::export_project_recovery_token(context, project_id, request).recovery_token;
    });
  }

  contract::RecoveryTokenGlobalImportResult open(const std::string& file) {
    return use([&] {
      return contract::import_recovery_token_global(
          context,
          {.pin = "velvet badger lantern", .recovery_token = file}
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
                 false,
                 std::nullopt
      )
          .items.at(0);
    });
  }

  std::vector<std::string> titles(const std::string& project_id) {
    return use([&] {
      std::vector<std::string> out;
      for (const auto& card : holder::card::CardRepo(db).list_all(project_id))
        if (!card.deleted_at) out.push_back(card.title);
      std::ranges::sort(out);
      return out;
    });
  }

  holder::sync::ProjectSyncResult try_sync(const std::string& project_id) {
    return use([&] {
      return holder::sync::run_project_sync(
          db,
          &fts,
          git,
          project_id,
          {.pull = true,
           .push = true,
           .branch = "",
           .now = 6,
           .finish_home =
               [&](const std::string& id) {
                 contract::use_project_as_home(context, id);
               }}
      );
    });
  }

  void sync(const std::string& project_id) {
    const auto result = try_sync(project_id);
    INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  }

  void write_text(
      const std::string& project_id,
      const std::string& card_id,
      const std::string& text
  ) {
    use([&] {
      contract::CardUpdate update;
      update.content = text;
      update.base_revision = contract::get_card(context, project_id, card_id).revision;
      contract::update_card(context, project_id, card_id, update);
    });
  }

  void rename(const std::string& project_id, const std::string& card_id, const std::string& title) {
    use([&] {
      contract::CardUpdate update;
      update.title = title;
      update.base_revision = contract::get_card(context, project_id, card_id).revision;
      contract::update_card(context, project_id, card_id, update);
    });
  }

  contract::Card card(const std::string& project_id, const std::string& card_id) {
    return use([&] {
      return contract::get_card(context, project_id, card_id);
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

// Moving a card locks two projects as well, the one whose folder sorts first before the other.
TEST_CASE(
    "Taking up a Home locks the two in the order that moving a card does",
    "[contract][projects][home][use-home]"
) {
  using namespace std::chrono_literals;
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.context.projects_root = phone.root / "earlier"; // Sorts before "projects".
  phone.open(world.laptop.file_of(home));
  const auto chosen = holder::git::repo_mutex_for(phone.stored(home)->root_path);
  const auto own = holder::git::repo_mutex_for(phone.stored(phone.first_home)->root_path);
  phone.use([&] {
    std::future<void> taking_up;
    int held = 0; // How many times in a row this device's own was locked.
    {
      const std::unique_lock moving(*chosen);
      taking_up = std::async(std::launch::async, [&] {
        contract::use_project_as_home(phone.context, home);
      });
      for (int tries = 0; tries < 50 && held < 20; ++tries) {
        std::this_thread::sleep_for(20ms);
        const std::unique_lock next(*own, std::try_to_lock);
        held = next ? 0 : held + 1;
      }
      CHECK(taking_up.wait_for(0s) == std::future_status::timeout);
    }
    taking_up.get();
    // Held all along, each would have waited for the other for ever.
    CHECK(held < 20);
  });
  CHECK(phone.is_home(home));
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
    // Bringing it back would only make a second, empty Home.
    CHECK(contract::list_missing_projects(phone.context, false).empty());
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

TEST_CASE("A welcome card someone used moves too", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const auto welcome = phone.welcome();
  const auto own = *phone.stored(phone.first_home);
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
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
  CHECK(phone.titles(home).size() == 2);
  CHECK(holder::card::CardRepo(phone.db).get(welcome.card_id)->project_id == home);
  // Its old folder stays, but is not used, or found again.
  CHECK(fs::exists(own.root_path));
  const auto roots = holder::core::ProjectRegistry(phone.context.registry_path)
                         .discover_roots(phone.context.projects_root);
  CHECK(std::ranges::none_of(roots, [&](const fs::path& root) {
    return fs::equivalent(root, own.root_path);
  }));
}

TEST_CASE("A Home that can't be moved is left alone", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  const auto own = *phone.stored(phone.first_home);
  SECTION("Something Holder doesn't know was put in it") {
    std::ofstream(fs::path(own.root_path) / "notes.txt") << "mine";
  }
  SECTION("Its server can't be reached, so its other devices couldn't follow") {
    phone.use([&] {
      contract::ProjectUpdate update;
      update.git_remote_url = (world.dir / "nowhere.git").string();
      contract::update_project(phone.context, phone.first_home, update);
    });
  }
  phone.open(world.laptop.file_of(home));
  CHECK_THROWS(phone.use_as_home(home));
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

TEST_CASE(
    "Home's file unlocks every project in a copied Holder folder",
    "[contract][projects][home][recovery]"
) {
  Device device(holder::test::make_temp_dir() / "copy");
  // None of them has ever been on a server.
  const auto garden = device.make("Garden").project_id;
  const auto work = device.make("Work").project_id;
  const auto card = device.write(garden, "Beans");
  const auto file = device.file_of(device.first_home);

  // The keys are in the keyring, so a copy of the folder doesn't have them.
  for (const auto& key : fs::directory_iterator(device.root / "keys"))
    fs::remove_all(key.path());
  CHECK_THROWS(device.write(garden, "Peas"));
  CHECK_THROWS(device.write(work, "Monday"));

  const auto opened = device.open(file);
  CHECK_FALSE(opened.project_created);
  CHECK_NOTHROW(device.write(garden, "Peas"));
  CHECK_NOTHROW(device.write(work, "Monday"));
  CHECK_NOTHROW(device.write(device.first_home, "Hello"));
  CHECK(device.use([&] {
    return contract::get_card(device.context, garden, card.card_id).title;
  }) == "Beans");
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

TEST_CASE("Two Homes that were both used become one", "[contract][projects][home][use-home]") {
  World world;
  auto& [dir, laptop, phone] = world;
  laptop.write(laptop.first_home, "Laptop's card");
  const auto home = world.synced_home();
  const auto photos = phone.make("Photos");
  const auto& own = phone.first_home;

  const auto shopping = phone.write(own, "Shopping");
  const auto milk = phone.write(own, "Milk");
  const auto gone = phone.write(own, "Thrown away");
  const auto outside = phone.write(photos.project_id, "Holiday");
  std::string person;
  std::string file;
  std::string text;
  std::string translation;
  contract::AssetImport ticket;
  phone.use([&] {
    contract::NewLink link;
    link.target_type = contract::NewLinkTargetType::Card;
    link.target_id = milk.card_id;
    contract::add_card_link(phone.context, own, shopping.card_id, link);
    // From another project, into the Home that goes.
    link.target_project_id = own;
    contract::add_card_link(phone.context, photos.project_id, outside.card_id, link);
    contract::add_card_tag(phone.context, own, milk.card_id, "food");
    contract::NewMilestone milestone;
    milestone.description = "Buy it";
    contract::add_card_milestone(phone.context, own, milk.card_id, milestone);
    contract::trash_card(phone.context, own, gone.card_id, contract::TrashCardChildren::Promote);
    person = contract::create_identity(phone.context, own).identity_id;
    contract::NewLink about;
    about.target_type = contract::NewLinkTargetType::Identity;
    about.target_id = person;
    about.kind = "about";
    contract::add_card_link(phone.context, own, milk.card_id, about);

    contract::NewStorageLocation location;
    location.project_id = own;
    location.name = "Local";
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    const auto place = contract::create_storage_location(phone.context, location).location_id;
    file = (dir / "ticket.pdf").string();
    std::ofstream(file) << "%PDF-1.4\nticket\n";
    ticket = contract::import_asset_file(phone.context, {own, milk.card_id, place, file});
    const auto asset = contract::get_resource(phone.context, own, ticket.resource_id).assets.at(0);
    contract::NewResource extraction;
    extraction.type = "extraction";
    extraction.label = "Ticket";
    extraction.metadata = holder::model::ResourceMetadata{
        {"extraction.source.resource_id", {ticket.resource_id}},
        {"extraction.source.asset_id", {ticket.asset_id}},
        {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
        {"extraction.operation", {"pdf_embedded_text"}},
        {"extraction.processor", {"test"}},
        {"extraction.processor_version", {"1"}},
        {"extraction.text_layout", {"reading_order"}},
        {"extraction.pages", {"Bonjour"}},
    };
    text = contract::create_resource(phone.context, own, extraction).resource_id;
    const auto pending = contract::pending_automatic_translation(phone.context, own, text, "en");
    REQUIRE(pending.pinned);
    translation = contract::save_automatic_translation(
                      phone.context,
                      own,
                      {pending.pinned->source,
                       "en",
                       {{1, "Hello", std::nullopt}},
                       {"test", "1", std::nullopt, std::nullopt, "fr"}}
    ).saved->resource_id;
  });

  phone.open(laptop.file_of(home));
  phone.use_as_home(home);

  const std::vector<std::string> everything{
      "Laptop's card",
      "Milk",
      "Shopping",
      "Welcome to Holder"
  };
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(own));
  // Only the welcome card nobody touched is dropped.
  CHECK(phone.titles(home) == everything);
  phone.use([&] {
    CHECK(holder::card::CardRepo(phone.db).get(gone.card_id)->deleted_at);
    const auto links = contract::list_card_links(phone.context, home, shopping.card_id, false);
    REQUIRE(links.size() == 1);
    CHECK(links[0].target_id == milk.card_id);
    const auto into =
        contract::list_card_links(phone.context, photos.project_id, outside.card_id, false);
    REQUIRE(into.size() == 1);
    CHECK(into[0].target_project_id == home);
    CHECK(contract::search_cards(phone.context, home, "Milk", 10, 0).size() == 1);
    CHECK(contract::get_identity(phone.context, home, person).identity_id == person);
    // The file in storage is still locked with the old Home's key.
    const auto copy = dir / "phone-copy.pdf";
    contract::retrieve_asset_file(
        phone.context,
        ticket.resource_id,
        ticket.asset_id,
        std::nullopt,
        copy.string()
    );
    CHECK(holder::core::RealFs().read_file(copy) == holder::core::RealFs().read_file(file));
    // The translation is up to date, so it isn't made a second time.
    CHECK_FALSE(contract::pending_automatic_translation(phone.context, home, text, "en").pinned);
  });

  // The laptop gets it all, and the key to the file.
  phone.sync(home);
  laptop.sync(home);
  CHECK(laptop.titles(home) == everything);
  fs::copy(phone.root / "data", laptop.root / "data", fs::copy_options::recursive);
  laptop.use([&] {
    const auto copy = dir / "laptop-copy.pdf";
    contract::retrieve_asset_file(
        laptop.context,
        ticket.resource_id,
        ticket.asset_id,
        std::nullopt,
        copy.string()
    );
    CHECK(holder::core::RealFs().read_file(copy) == holder::core::RealFs().read_file(file));
  });

  // Rebuilding from its files gives the same.
  phone.use([&] {
    holder::store::Rebuilder(phone.db, &phone.fts).rebuild_project(*phone.stored(home));
  });
  CHECK(phone.titles(home) == everything);
}

TEST_CASE("Merging Homes finishes after it was stopped", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  const auto own = *phone.stored(phone.first_home);
  phone.open(world.laptop.file_of(home));
  // As it is when Holder is stopped once the cards are in both.
  phone.use([&] {
    const auto chosen = *phone.stored(home);
    holder::core::RealFs().write_file(
        fs::path(chosen.root_path) / ".git/holder-taking-in-home",
        own.project_id
    );
    holder::home::copy_home_into(phone.git, own, chosen, {}, 7);
    // Written after that.
    contract::NewCard card;
    card.title = "Mine too";
    contract::create_card(phone.context, own.project_id, card);
  });
  const fs::path root = phone.stored(home)->root_path;
  const auto start = [&] {
    phone.use([&] {
      contract::ensure_home_project(phone.context);
    });
  };
  SECTION("At the next start") {}
  SECTION("Though the next start can't") {
    phone.db.exec(
        "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
    );
    start();
    CHECK(phone.is_home(own.project_id));
    CHECK(fs::exists(root / ".git/holder-taking-in-home"));
    CHECK_FALSE(holder::project::is_deleted_here(own.root_path));
    phone.db.exec("DROP TRIGGER stuck;");
  }
  start();
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(own.project_id));
  phone.sync(home);
  const auto titles = phone.titles(home);
  CHECK(std::ranges::count(titles, "Mine") == 1);
  CHECK(std::ranges::count(titles, "Mine too") == 1);
  CHECK_FALSE(fs::exists(root / ".git/holder-taking-in-home"));
}

TEST_CASE(
    "A phone that loses its database after a merge still opens",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  const fs::path old = phone.stored(phone.first_home)->root_path;
  phone.open(world.laptop.file_of(home));
  // A phone keeps no list of where its projects are.
  phone.context.registry_path.clear();
  phone.use_as_home(home);
  REQUIRE(fs::exists(old));
  const auto titles = phone.titles(home);
  std::ifstream in(SCHEMA_SQL_PATH);
  const std::string schema{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  phone.use([&] {
    // This looks for its database elsewhere, so it finds only the projects' folders.
    const auto ready = holder::capi::rebuild_readiness_path(phone.root);
    fs::create_directories(ready.parent_path());
    holder::platform::mark_database_rebuild_ready(ready);
    holder_context* opened = nullptr;
    holder_error* error = nullptr;
    const int result =
        holder_context_open(phone.root.string().c_str(), schema.c_str(), &opened, &error);
    INFO((error ? holder_error_message(error) : ""));
    REQUIRE(result == HOLDER_OK);
    std::vector<std::string> found;
    for (const auto& card : holder::card::CardRepo(opened->db).list_all(home))
      found.push_back(card.title);
    std::ranges::sort(found);
    CHECK(found == titles);
    CHECK_FALSE(holder::project::ProjectRepo(opened->db).get(phone.first_home));
    holder_context_destroy(opened);
  });
}

TEST_CASE("What Holder's AI saved doesn't stop a merge", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  const fs::path own = phone.stored(phone.first_home)->root_path;
  for (const auto* path :
       {"ai_nudge_dismissals/11/11/1111.json", "ai_thread_state/22/22/22.json"}) {
    fs::create_directories((own / path).parent_path());
    std::ofstream(own / path) << "anything";
  }
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK(std::ranges::count(phone.titles(home), "Mine") == 1);
  const fs::path root = phone.stored(home)->root_path;
  CHECK_FALSE(fs::exists(root / "ai_nudge_dismissals"));
  CHECK_FALSE(fs::exists(root / "ai_thread_state"));
}

TEST_CASE(
    "The devices in a Home stay behind when it merges",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  phone.use([&] {
    const auto id = holder::identity::uuid_v4();
    holder::home::note_device_being_added(
        phone.git,
        *phone.stored(phone.first_home),
        id,
        "Tablet",
        5
    );
  });
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK(std::ranges::count(phone.titles(home), "Mine") == 1);
  CHECK(phone
            .use([&] {
              return holder::home::list_home_devices(*phone.stored(home));
            })
            .empty());
}

TEST_CASE("Who someone is in a Home comes along with it", "[contract][projects][home][use-home]") {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  const std::string me = "66666666-6666-4666-8666-666666666666";
  holder::git::RealGitOps git;
  const auto own = *phone.stored(phone.first_home);
  phone.use([&] {
    return holder::home::my_identity(
        phone.db,
        git,
        own,
        5,
        holder::home::IdentityChange{std::nullopt, me}
    );
  });
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  const auto now = phone.use([&] {
    return holder::home::my_identity(phone.db, git, *phone.stored(home), 6, std::nullopt);
  });
  CHECK(now == me);
}

TEST_CASE(
    "A file Holder was stopped while writing doesn't stop a merge",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const fs::path own = phone.stored(phone.first_home)->root_path;
  bool used = false;
  SECTION("in a Home that was used") {
    used = true;
    phone.write(phone.first_home, "Mine");
  }
  SECTION("in a Home nobody used") {}
  fs::create_directories(own / "cards" / "11" / "11");
  std::ofstream(own / "cards" / "11" / "11" / ".holder-write-empty");
  std::ofstream(own / "cards" / "11" / "11" / ".holder-write-cut-short") << "HolderPriv1\n{\"ci";
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK(std::ranges::count(phone.titles(home), "Mine") == (used ? 1 : 0));
  // They aren't copied, and an unused Home still goes for good.
  CHECK_FALSE(fs::exists(fs::path(phone.stored(home)->root_path) / "cards" / "11" / "11"));
  CHECK(fs::exists(own) == used);
}

TEST_CASE(
    "Cards under the welcome card stay under it when Homes merge",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  const auto parent = phone.welcome().card_id;
  const auto child = phone.use([&] {
    contract::NewCard card;
    card.title = "Below";
    card.parent_card_id = parent;
    return contract::create_card(phone.context, phone.first_home, card);
  });
  phone.open(world.laptop.file_of(home));
  phone.use_as_home(home);
  const auto moved = holder::card::CardRepo(phone.db).get(child.card_id);
  REQUIRE(moved);
  CHECK(moved->project_id == home);
  CHECK(moved->parent_card_id == parent);
  CHECK(holder::card::CardRepo(phone.db).get(parent));
}

TEST_CASE(
    "Merging into a Home whose last pull was stopped loses nothing",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  phone.open(laptop.file_of(home));
  // Both devices have changed it, and Holder is stopped once the pull has joined the two.
  phone.write(home, "From the phone");
  laptop.write(home, "From the laptop");
  laptop.push(home);
  const fs::path root = phone.stored(home)->root_path;
  phone.use([&] {
    phone.git.open_or_init(root);
    phone.git.fetch_remote("origin");
    holder::git::GitRepo here;
    here.open_existing(root);
    phone.git.merge_remote_taking_theirs_for_conflicts(
        "origin",
        here.head_oid().value(),
        phone.git.fetched_remote_oid_hex("origin").value()
    );
  });
  REQUIRE(holder::git::pull_interrupted(root));

  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  // The next pull brings in the laptop's card, and undoing the last one doesn't take these out.
  phone.sync(home);
  CHECK_FALSE(holder::git::pull_interrupted(root));
  laptop.sync(home);
  const std::vector<std::string> all{
      "From the laptop",
      "From the phone",
      "Mine",
      "Welcome to Holder"
  };
  CHECK(phone.titles(home) == all);
  CHECK(laptop.titles(home) == all);
}

TEST_CASE(
    "A merge that fails leaves both Homes as they were",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  phone.open(world.laptop.file_of(home));
  const auto before = phone.titles(home);
  phone.db.exec(
      "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
  );
  CHECK_THROWS(phone.use_as_home(home));
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));
  CHECK(phone.titles(phone.first_home) == std::vector<std::string>{"Mine", "Welcome to Holder"});
  // Its cards aren't in the other one, where the next sync would find them twice.
  phone.sync(home);
  CHECK(phone.titles(home) == before);
  phone.db.exec("DROP TRIGGER stuck;");
  phone.use_as_home(home);
  CHECK(phone.titles(home) == std::vector<std::string>{"Mine", "Welcome to Holder"});
}

TEST_CASE("A Home whose key is gone can be replaced", "[contract][projects][home][use-home]") {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto home = world.synced_home();
  const auto garden = phone.make("Garden").project_id;
  const auto linking = phone.write(garden, "Plan").card_id;
  const auto mine = phone.write(phone.first_home, "Mine").card_id;
  const auto under = phone.write(phone.first_home, "Under it").card_id;
  const auto binned = phone.write(phone.first_home, "Binned").card_id;
  const std::string text = "What I wrote, \"as it is\": #idea\n\n- Größe\n";
  phone.use([&] {
    contract::CardUpdate update;
    update.content = text;
    update.overwrite = true;
    contract::update_card(phone.context, phone.first_home, mine, update);
    contract::CardUpdate move;
    move.parent_card_id = mine;
    contract::update_card(phone.context, phone.first_home, under, move);
    contract::trash_card(
        phone.context,
        phone.first_home,
        binned,
        contract::TrashCardChildren::Promote
    );
    contract::add_card_tag(phone.context, phone.first_home, under, "later");
    contract::NewMilestone milestone;
    milestone.description = "Do it";
    contract::add_card_milestone(phone.context, phone.first_home, under, milestone);
    contract::NewLink link;
    link.target_type = contract::NewLinkTargetType::Card;
    link.target_id = mine;
    link.target_project_id = phone.first_home;
    contract::add_card_link(phone.context, garden, linking, link);
  });
  const auto old = *phone.stored(phone.first_home);
  phone.open(laptop.file_of(home));
  const auto key = phone.root / "keys" / (*old.project_key_id + ".key");
  const auto kept_key = dir / "kept.key";
  fs::rename(key, kept_key);

  phone.use_as_home(home);
  CHECK(phone.is_home(home));
  CHECK_FALSE(phone.stored(phone.first_home));
  CHECK(phone.titles(home) == std::vector<std::string>{"Mine", "Under it", "Welcome to Holder"});
  phone.use([&] {
    const auto read = [&](const std::string& id) {
      const auto card = *holder::card::CardRepo(phone.db).get(id);
      return holder::core::parse_card_for_change(
          holder::privacy::decrypt_project_blob(
              home,
              *phone.stored(home)->project_key_id,
              holder::core::RealFs().read_file(
                  fs::path(phone.stored(home)->root_path) / card.rel_path
              )
          ),
          card
      );
    };
    CHECK(read(mine).body == text);
    CHECK(read(mine).tags.empty()); // It is in the text.
    CHECK(read(under).card.parent_card_id == mine);
    CHECK(read(under).tags == std::vector<std::string>{"later"});
    CHECK(read(under).milestones.at(0).description == "Do it");
    // Search doesn't have what is in the Trash.
    CHECK_FALSE(holder::card::CardRepo(phone.db).get(binned));
    CHECK(contract::search_cards(phone.context, home, "Größe", 10, 0).size() == 1);
    const auto links = contract::list_card_links(phone.context, garden, linking, false);
    REQUIRE(links.size() == 1);
    CHECK(links[0].target_project_id == home);
  });
  // Its folder keeps everything, for when the key turns up.
  CHECK(fs::exists(fs::path(old.root_path) / ".git"));
  CHECK(fs::exists(fs::path(old.root_path) / "cards"));
  CHECK_FALSE(holder::home::home_to_finish(phone.db));
  const auto listed = phone.listed();
  CHECK(std::ranges::find(listed, garden) != listed.end());

  // The other device gets them too, and doing it again changes nothing.
  phone.sync(home);
  laptop.sync(home);
  CHECK(laptop.titles(home) == phone.titles(home));
  phone.use_as_home(home);
  CHECK(phone.titles(home) == std::vector<std::string>{"Mine", "Under it", "Welcome to Holder"});
}

TEST_CASE(
    "A Home whose key is gone stays if the switch fails",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  phone.open(world.laptop.file_of(home));
  const auto before = phone.titles(home);
  fs::remove(phone.root / "keys" / (*phone.stored(phone.first_home)->project_key_id + ".key"));
  phone.db.exec(
      "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
  );
  CHECK_THROWS(phone.use_as_home(home));
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));
  phone.sync(home);
  CHECK(phone.titles(home) == before);
  phone.db.exec("DROP TRIGGER stuck;");
  phone.use_as_home(home);
  CHECK(phone.titles(home) == std::vector<std::string>{"Mine", "Welcome to Holder"});
}

TEST_CASE(
    "A Home whose key may still be in a locked keyring is left alone",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.write(phone.first_home, "Mine");
  phone.open(world.laptop.file_of(home));
  const auto before = phone.titles(home);
  const auto own = *phone.stored(phone.first_home);

  bool all_locked = false;
  SECTION("Only this one's") {}
  SECTION("Like every other key") { all_locked = true; }
  holder::privacy::platform_keyring_set_external_provider(
      [&](const holder::privacy::PlatformKeyringSecretRef& ref
      ) -> holder::privacy::PlatformKeyringLookupResult {
        if (all_locked || ref.project_id == phone.first_home)
          return {std::nullopt, "the keyring is locked"};
        const auto key = phone.root / "keys" / (*phone.stored(home)->project_key_id + ".key");
        return {holder::core::RealFs().read_file(key), std::nullopt};
      },
      [](const auto&, const auto&, const auto&) {
        return std::optional<std::string>("locked");
      },
      [](const auto&) {
        return std::optional<std::string>("locked");
      }
  );
  {
    holder::test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", "");
    holder::test::unset_env_var("HOLDER_TEST_KEYSTORE_DIR");
    CHECK_THROWS_AS(
        contract::use_project_as_home(phone.context, home),
        contract::KeyringUnavailable
    );
  }
  holder::privacy::platform_keyring_clear_external_provider();
  CHECK(phone.is_home(phone.first_home));
  CHECK_FALSE(phone.is_home(home));
  CHECK(fs::exists(own.root_path));
  CHECK(phone.titles(home) == before);
}

TEST_CASE(
    "What the database can read of a Home comes along without its key",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto home = world.synced_home();
  const auto own = phone.first_home;
  const auto card = phone.write(own, "Mine").card_id;
  const auto binned = phone.write(own, "Binned").card_id;
  const std::string thread = "33333333-3333-4333-8333-333333333333";
  const std::string about_binned = "44444444-4444-4444-8444-444444444444";
  const auto say = [&](const std::string& id, const std::string& on, const std::string& text) {
    holder::model::AiMessage message;
    message.message_id = id;
    message.thread_id = on;
    message.role = "user";
    message.source = "manual";
    message.content = text;
    message.created_at = 7;
    holder::ai::AiMessageRepo(phone.db, &phone.fts, nullptr, &phone.git).append(message);
  };
  std::string person;
  contract::AssetImport ticket;
  const auto file = (dir / "ticket.pdf").string();
  std::ofstream(file) << "%PDF-1.4\nticket\n";
  phone.use([&] {
    for (const auto& [id, on] : {std::pair{thread, card}, std::pair{about_binned, binned}}) {
      holder::model::AiThread talk;
      talk.thread_id = id;
      talk.project_id = own;
      talk.card_id = on;
      talk.title = "Talk";
      talk.created_at = talk.updated_at = 7;
      holder::ai::AiThreadRepo(phone.db).create(talk);
      holder::ai::write_ai_thread_manifest(phone.git, *phone.stored(own), talk);
    }
    say("55555555-5555-4555-8555-555555555555", thread, "Precious talk");
    say("66666666-6666-4666-8666-666666666666", about_binned, "About the other");
    say("77777777-7777-4777-8777-777777777777", thread, "Thrown away");
    holder::ai::AiMessageRepo(phone.db, &phone.fts, nullptr, &phone.git)
        .trash("77777777-7777-4777-8777-777777777777", 8);
    person = contract::create_identity(phone.context, own).identity_id;
    contract::NewLink about;
    about.target_type = contract::NewLinkTargetType::Identity;
    about.target_id = person;
    about.kind = "about";
    contract::add_card_link(phone.context, own, card, about);
    contract::NewStorageLocation location;
    location.project_id = own;
    location.name = "Local";
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    const auto place = contract::create_storage_location(phone.context, location).location_id;
    ticket = contract::import_asset_file(phone.context, {own, card, place, file});
    contract::trash_card(phone.context, own, binned, contract::TrashCardChildren::Promote);
  });
  phone.open(laptop.file_of(home));
  const auto key = phone.root / "keys" / (*phone.stored(own)->project_key_id + ".key");
  fs::rename(key, dir / "kept.key");

  phone.use_as_home(home);
  const auto check = [&](Device& device) {
    device.use([&] {
      const holder::ai::AiMessageRepo messages(device.db, nullptr);
      const auto talk = messages.list_by_thread(thread);
      REQUIRE(talk.size() == 2); // One is in the Trash.
      CHECK(talk[0].content == "Precious talk");
      CHECK(messages.list_by_thread(about_binned).at(0).content == "About the other");
      CHECK(messages.list_deleted_by_project(home).at(0).content == "Thrown away");
      CHECK(holder::ai::AiThreadRepo(device.db).get(thread)->card_id == card);
      CHECK_FALSE(holder::ai::AiThreadRepo(device.db).get(about_binned)->card_id);
      CHECK(contract::get_identity(device.context, home, person).identity_id == person);
      CHECK(contract::list_card_links(device.context, home, card, false).size() == 2);
      CHECK(
          contract::get_resource(device.context, home, ticket.resource_id).assets.at(0).asset_id ==
          ticket.asset_id
      );
    });
  };
  check(phone);
  phone.sync(home);
  laptop.sync(home);
  check(laptop);

  // The attachment is locked with the old key, and opens again if that turns up.
  const auto fetch = [&](const std::string& name) {
    return phone.use([&] {
      const auto copy = dir / name;
      contract::retrieve_asset_file(
          phone.context,
          ticket.resource_id,
          ticket.asset_id,
          std::nullopt,
          copy.string()
      );
      return holder::core::RealFs().read_file(copy);
    });
  };
  CHECK_THROWS(fetch("locked.pdf"));
  fs::rename(dir / "kept.key", key);
  CHECK(fetch("open.pdf") == holder::core::RealFs().read_file(file));
}

TEST_CASE(
    "Another device can still have both Homes after one without its key was replaced",
    "[contract][projects][home][use-home]"
) {
  World world;
  auto& [dir, laptop, phone] = world;
  const auto home = world.synced_home();
  const auto own = phone.first_home;
  const auto mine = phone.write(own, "Mine").card_id;
  const auto under = phone.write(own, "Under it").card_id;
  const auto garden = phone.make("Garden").project_id;
  const auto linking = phone.write(garden, "Plan").card_id;
  std::string resource;
  phone.use([&] {
    contract::CardUpdate move;
    move.parent_card_id = mine;
    contract::update_card(phone.context, own, under, move);
    contract::NewMilestone milestone;
    milestone.description = "Do it";
    contract::add_card_milestone(phone.context, own, mine, milestone);
    contract::NewLink link;
    link.target_type = contract::NewLinkTargetType::Card;
    link.target_id = under;
    contract::add_card_link(phone.context, own, mine, link);
    link.target_project_id = own;
    contract::add_card_link(phone.context, garden, linking, link);
    contract::NewStorageLocation location;
    location.project_id = own;
    location.name = "Local";
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    const auto place = contract::create_storage_location(phone.context, location).location_id;
    const auto file = (dir / "ticket.pdf").string();
    std::ofstream(file) << "%PDF-1.4\nticket\n";
    resource = contract::import_asset_file(phone.context, {own, mine, place, file}).resource_id;
    contract::ProjectUpdate update;
    update.git_remote_url = world.server("phone-home");
    contract::update_project(phone.context, own, update);
  });
  phone.push(own);
  const auto old_file = phone.file_of(own);
  Device tablet(dir / "tablet");
  tablet.open(old_file);
  tablet.use_as_home(own);
  tablet.sync(own);

  phone.open(laptop.file_of(home));
  fs::remove(phone.root / "keys" / (*phone.stored(own)->project_key_id + ".key"));
  SECTION("At once") {}
  SECTION("After a try that failed") {
    phone.db.exec(
        "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
    );
    CHECK_THROWS(phone.use_as_home(home));
    phone.db.exec("DROP TRIGGER stuck;");
  }
  SECTION("Stopped once the cards are in both, and finished at the next start") {
    phone.use([&] {
      const auto chosen = *phone.stored(home);
      holder::core::RealFs().write_file(
          fs::path(chosen.root_path) / ".git/holder-taking-in-home",
          own
      );
      const auto from = *phone.stored(own);
      REQUIRE_FALSE(holder::home::save_readable_into(phone.db, phone.git, from, chosen, 7).empty());
      contract::ensure_home_project(phone.context);
    });
    REQUIRE(phone.is_home(home));
  }
  phone.use_as_home(home);
  phone.sync(home);

  // The tablet, where nothing was wrong, can have both.
  tablet.open(laptop.file_of(home));
  tablet.sync(home);
  const std::vector<std::string> all{"Mine", "Under it", "Welcome to Holder"};
  CHECK(tablet.titles(home) == all);
  CHECK(tablet.titles(own) == all);
  // So can the phone, if it is given the old one's key.
  phone.open(old_file);
  phone.sync(own);
  CHECK(phone.titles(own) == all);
  CHECK(phone.titles(home) == all);

  phone.use([&] {
    std::string new_mine;
    std::string new_under;
    for (const auto& card : holder::card::CardRepo(phone.db).list_all(home)) {
      if (card.title == "Mine") new_mine = card.card_id;
      if (card.title == "Under it") new_under = card.card_id;
    }
    CHECK(new_mine != mine);
    CHECK(new_under != under);
    CHECK(holder::card::CardRepo(phone.db).get(new_under)->parent_card_id == new_mine);
    const auto links = contract::list_card_links(phone.context, home, new_mine, false);
    REQUIRE(links.size() == 2);
    for (const auto& link : links) {
      if (link.target_type == contract::LinkTargetType::Card)
        CHECK(link.target_id == new_under);
      else
        CHECK(contract::get_resource(phone.context, home, link.target_id).assets.size() == 1);
    }
    const auto into = contract::list_card_links(phone.context, garden, linking, false);
    REQUIRE(into.size() == 1);
    CHECK(into[0].target_project_id == home);
    CHECK(into[0].target_id == new_under);
    CHECK(contract::get_resource(phone.context, own, resource).assets.size() == 1);
  });
}

namespace {

// Somebody keeps writing while this waits for the network.
struct SlowNetwork : holder::git::RemoteGit {
  std::shared_ptr<holder::git::RemoteGit> real = holder::git::in_process_remote_git();
  std::function<void()> after_push;

  std::optional<std::string> fetch(const holder::git::RemoteTransfer& transfer) override {
    return real->fetch(transfer);
  }
  std::vector<std::string> list(
      const holder::git::RemoteTransfer& transfer,
      const std::string& prefix
  ) override {
    return real->list(transfer, prefix);
  }
  holder::git::PushResult push(
      const holder::git::RemoteTransfer& transfer,
      const std::string& branch
  ) override {
    auto result = real->push(transfer, branch);
    after_push();
    return result;
  }
  holder::git::RemoteProbeResult probe(
      const std::string& url,
      const holder::git::RemoteAccess& access
  ) override {
    return real->probe(url, access);
  }
};

// The laptop has one Home. The phone and the tablet share another, also on a server, with cards.
struct TwoSyncedHomes : World {
  Device tablet{dir / "tablet"};
  std::string kept;
  std::string other;
  std::string shopping;
  std::string milk;

  TwoSyncedHomes() {
    laptop.write(laptop.first_home, "Laptop's card");
    kept = synced_home();
    other = phone.first_home;
    phone.use([&] {
      contract::ProjectUpdate update;
      update.git_remote_url = server("phone-home");
      contract::update_project(phone.context, other, update);
    });
    shopping = phone.write(other, "Shopping").card_id;
    milk = phone.write(other, "Milk").card_id;
    phone.write_text(other, shopping, "eggs\n\nflour\n\nbread\n");
    phone.sync(other);
    tablet.open(phone.file_of(other));
    tablet.sync(other);
    tablet.use_as_home(other);
    REQUIRE(tablet.is_home(other));
    REQUIRE_FALSE(tablet.stored(tablet.first_home));
  }

  std::string tablets_late_card(Device& device) {
    for (const auto& card : holder::card::CardRepo(device.db).list_all(kept))
      if (card.title == "Tablet's late card") return card.card_id;
    return {};
  }

  void phone_uses_kept() {
    phone.open(laptop.file_of(kept));
    phone.sync(kept);
    phone.use_as_home(kept);
    phone.sync(kept);
  }

  // Until nobody has anything left to send.
  void everybody_syncs() {
    for (int round = 0; round < 3; ++round)
      for (auto* device : {&phone, &tablet, &laptop})
        for (const auto& id : {other, kept})
          if (device->stored(id)) device->sync(id);
  }

  void check_one_home(const std::string& id, const std::vector<std::string>& titles) {
    for (auto* device : {&laptop, &phone, &tablet}) {
      INFO(device->root.string());
      CHECK(device->is_home(id));
      CHECK_FALSE(device->stored(id == kept ? other : kept));
      CHECK(device->titles(id) == titles);
    }
  }
};

} // namespace

TEST_CASE("A Home that syncs isn't merged before its other devices are told", "[use-home]") {
  TwoSyncedHomes world;
  auto& phone = world.phone;
  phone.open(world.laptop.file_of(world.kept));
  phone.sync(world.kept);
  phone.use([&] {
    CHECK_THROWS_AS(
        holder::home::use_home(phone.db, &phone.fts, phone.git, world.kept, {}, 8),
        holder::model::ConflictError
    );
  });
  CHECK(phone.is_home(world.other));
  CHECK(phone.stored(world.other));
  // The usual way tells them.
  phone.use_as_home(world.kept);
  world.everybody_syncs();
  world.check_one_home(world.kept, {"Laptop's card", "Milk", "Shopping", "Welcome to Holder"});
}

TEST_CASE(
    "A Home that syncs becomes part of another, and its other devices follow",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  auto& tablet = world.tablet;
  const auto photos = tablet.make("Photos", world.server("photos"));
  tablet.sync(photos.project_id);
  world.phone_uses_kept();
  CHECK(phone.is_home(world.kept));
  CHECK_FALSE(phone.stored(world.other));

  SECTION("With nothing new on them") {
    world.everybody_syncs();
    world.check_one_home(world.kept, {"Laptop's card", "Milk", "Shopping", "Welcome to Holder"});
  }
  SECTION("With changes they hadn't sent, while the kept Home changed too") {
    laptop.sync(world.kept);
    laptop.rename(world.kept, world.shopping, "Groceries");
    laptop.write_text(world.kept, world.shopping, "eggs from the farm\n\nflour\n\nbread\n");
    laptop.sync(world.kept);
    tablet.write_text(world.other, world.shopping, "eggs\n\nflour\n\nrye bread\n");
    tablet.write(world.other, "Tablet's card");
    tablet.use([&] {
      contract::trash_card(
          tablet.context,
          world.other,
          world.milk,
          contract::TrashCardChildren::Promote
      );
    });
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Groceries", "Laptop's card", "Tablet's card", "Welcome to Holder"}
    );
    for (auto* device : {&laptop, &phone, &tablet}) {
      CHECK(
          device->card(world.kept, world.shopping).content ==
          "eggs from the farm\n\nflour\n\nrye bread\n"
      );
      CHECK(holder::card::CardRepo(device->db).get(world.milk)->deleted_at);
    }
  }
  SECTION("With files in the kept Home's folder that Holder didn't put there") {
    tablet.sync(world.other);
    const auto root = fs::path(tablet.stored(world.kept)->root_path);
    std::ofstream(root / ".DS_Store") << "Finder";
    laptop.sync(world.kept);
    laptop.rename(world.kept, world.shopping, "Groceries");
    laptop.sync(world.kept);
    tablet.write_text(world.other, world.shopping, "from the tablet");
    // One of her own is named, and left alone.
    const auto notes = root / "notes.txt";
    std::ofstream(notes) << "mine";
    const auto stopped = tablet.try_sync(world.other);
    INFO(stopped.pull.error_message.value_or("") + stopped.push.error_message.value_or(""));
    CHECK(tablet.is_home(world.other));
    CHECK(holder::core::RealFs().read_file(notes) == "mine");
    const auto again = tablet.try_sync(world.kept);
    CHECK_FALSE(again.succeeded());
    CHECK(again.pull.error_message.value_or("").find("notes.txt") != std::string::npos);
    fs::remove(notes);
    world.everybody_syncs();
    world.check_one_home(world.kept, {"Groceries", "Laptop's card", "Milk", "Welcome to Holder"});
    CHECK(laptop.card(world.kept, world.shopping).content == "from the tablet");
    CHECK(fs::exists(root / ".DS_Store"));
  }
  SECTION("With a change that can't be combined, which keeps both") {
    laptop.sync(world.kept);
    laptop.write_text(world.kept, world.shopping, "from the laptop");
    laptop.sync(world.kept);
    tablet.write_text(world.other, world.shopping, "from the tablet");
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Laptop's card", "Milk", "Shopping", "Shopping (conflicted copy)", "Welcome to Holder"}
    );
  }
  SECTION("With a card they had deleted for good") {
    tablet.use([&] {
      contract::trash_card(
          tablet.context,
          world.other,
          world.milk,
          contract::TrashCardChildren::Promote
      );
      contract::empty_trash(tablet.context, world.other, contract::EmptyTrashType::Card);
    });
    world.everybody_syncs();
    world.check_one_home(world.kept, {"Laptop's card", "Shopping", "Welcome to Holder"});
  }
  SECTION("Though the kept Home was opened from its file there first") {
    tablet.write(world.other, "Tablet's card");
    tablet.open(laptop.file_of(world.kept));
    const auto early = tablet.try_sync(world.kept);
    CHECK_FALSE(early.succeeded());
    CHECK(early.pull.error_message->find("the Home on this device") != std::string::npos);
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Laptop's card", "Milk", "Shopping", "Tablet's card", "Welcome to Holder"}
    );
  }
  SECTION("Though it can't finish at first") {
    laptop.sync(world.kept);
    laptop.rename(world.kept, world.shopping, "Groceries");
    laptop.sync(world.kept);
    tablet.write_text(world.other, world.shopping, "from the tablet");
    tablet.sync(world.other);
    tablet.db.exec(
        "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
    );
    CHECK_FALSE(tablet.try_sync(world.kept).succeeded());
    CHECK(tablet.is_home(world.other));
    CHECK(tablet.titles(world.other).size() == 3);
    // Written while it is stuck.
    tablet.write(world.other, "Tablet's card");
    tablet.db.exec("DROP TRIGGER stuck;");
    SECTION("until its next sync") {}
    SECTION("as it was stopped before the copies were saved in Git") {
      const auto root = tablet.stored(world.kept)->root_path;
      holder::git::GitRepo repo;
      repo.open_existing(root);
      const auto before = *repo.current_blob_revision(
          ".holder/home/taken-in/" + world.other + ".json"
      );
      REQUIRE(repo.head_oid() != before);
      git_repository* opened = nullptr;
      REQUIRE(git_repository_open(&opened, root.c_str()) == 0);
      git_object* commit = nullptr;
      REQUIRE(git_revparse_single(&commit, opened, before.c_str()) == 0);
      REQUIRE(git_reset(opened, commit, GIT_RESET_MIXED, nullptr) == 0);
      git_object_free(commit);
      git_repository_free(opened);
      REQUIRE_FALSE(repo.uncommitted_files().empty());
    }
    SECTION("until the next start") {
      tablet.use([&] {
        contract::ensure_home_project(tablet.context);
      });
      CHECK(tablet.is_home(world.kept));
    }
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Groceries", "Laptop's card", "Milk", "Tablet's card", "Welcome to Holder"}
    );
    CHECK(tablet.card(world.kept, world.shopping).content == "from the tablet");
  }
  // The other projects came along, also those only the tablet had listed.
  for (auto* device : {&laptop, &phone, &tablet})
    CHECK(device->stored(photos.project_id));
}

TEST_CASE(
    "A card saved while Homes become one doesn't leave the other devices behind",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& phone = world.phone;
  auto& tablet = world.tablet;
  phone.open(world.laptop.file_of(world.kept));
  phone.sync(world.kept);
  phone.use([&] {
    CHECK(holder::home::tell_other_devices(phone.db, &phone.fts, phone.git, world.kept, 7));
  });
  tablet.write_text(world.other, world.shopping, "eggs\n\nflour\n\nrye bread\n");

  SECTION("Just after the other devices were told") {
    phone.write_text(world.other, world.shopping, "eggs from the farm\n\nflour\n\nbread\n");
    phone.rename(world.other, world.shopping, "Groceries");
    phone.write(world.other, "Late card");
    // It would name a commit that nobody else can get.
    phone.use([&] {
      CHECK_THROWS_AS(
          holder::home::use_home(phone.db, &phone.fts, phone.git, world.kept, {}, 8),
          holder::home::NotSentYet
      );
    });
    CHECK(phone.is_home(world.other));
    phone.use_as_home(world.kept);
  }
  SECTION("After it was stopped, while another device sent something too") {
    phone.sync(world.other);
    tablet.write(world.other, "Tablet's late card");
    tablet.sync(world.other);
    phone.write_text(world.other, world.shopping, "eggs from the farm\n\nflour\n\nbread\n");
    phone.rename(world.other, world.shopping, "Groceries");
    phone.write(world.other, "Late card");
    phone.use_as_home(world.kept);
    CHECK(phone.is_home(world.kept));
    CHECK(phone.titles(world.kept).size() == 6);
    phone.use([&] {
      contract::trash_card(
          phone.context,
          world.kept,
          world.tablets_late_card(phone),
          contract::TrashCardChildren::Promote
      );
    });
  }
  SECTION("After it was stopped, and its old Home synced") {
    phone.sync(world.other);
    phone.write_text(world.other, world.shopping, "eggs from the farm\n\nflour\n\nbread\n");
    phone.rename(world.other, world.shopping, "Groceries");
    phone.write(world.other, "Late card");
    // Its old Home is sent on the way.
    phone.sync(world.kept);
    CHECK(phone.is_home(world.kept));
  }
  SECTION("On a device that does the merging itself") {
    phone.rename(world.other, world.shopping, "Groceries");
    phone.write(world.other, "Late card");
    phone.sync(world.other);
    tablet.sync(world.other);
    tablet.write(world.other, "Tablet's late card");
    tablet.sync(world.kept);
    CHECK(tablet.is_home(world.kept));
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Groceries",
         "Laptop's card",
         "Late card",
         "Milk",
         "Tablet's late card",
         "Welcome to Holder"}
    );
    return;
  }
  world.everybody_syncs();
  world.check_one_home(
      world.kept,
      {"Groceries", "Laptop's card", "Late card", "Milk", "Welcome to Holder"}
  );
  for (auto* device : {&world.laptop, &phone, &tablet})
    CHECK(
        device->card(world.kept, world.shopping).content ==
        "eggs from the farm\n\nflour\n\nrye bread\n"
    );
}

TEST_CASE(
    "Two devices that each merge the same Homes don't double the cards",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& phone = world.phone;
  auto& tablet = world.tablet;
  phone.use([&] {
    contract::trash_card(
        phone.context,
        world.other,
        world.milk,
        contract::TrashCardChildren::Promote
    );
  });
  phone.sync(world.other);
  tablet.sync(world.other);
  phone.open(world.laptop.file_of(world.kept));
  phone.sync(world.kept);
  // The phone goes offline before the Home that is kept is sent.
  phone.use([&] {
    holder::home::tell_other_devices(phone.db, &phone.fts, phone.git, world.kept, 7);
    holder::home::use_home(phone.db, &phone.fts, phone.git, world.kept, {}, 8);
  });
  tablet.sync(world.other);
  tablet.sync(world.kept);
  CHECK(tablet.is_home(world.kept));
  SECTION("With nothing else changed") {
    world.everybody_syncs();
    world.check_one_home(world.kept, {"Laptop's card", "Shopping", "Welcome to Holder"});
  }
  SECTION("With one changed on the phone since, which is the only one there twice") {
    phone.rename(world.kept, world.shopping, "Groceries");
    world.everybody_syncs();
    world.check_one_home(
        world.kept,
        {"Groceries (conflicted copy)", "Laptop's card", "Shopping", "Welcome to Holder"}
    );
  }
  for (auto* device : {&world.laptop, &phone, &tablet})
    device->use([&] {
      CHECK(holder::card::CardRepo(device->db).list_all(world.kept).size() <= 5);
    });
}

TEST_CASE(
    "Two devices that each chose the other's Home end up with the same one",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  phone.open(laptop.file_of(world.kept));
  phone.sync(world.kept);
  laptop.open(phone.file_of(world.other));
  laptop.sync(world.other);
  // The phone is stopped once its Home's other devices have been told, so neither hears of the
  // other's choice in time.
  phone.use([&] {
    holder::home::tell_other_devices(phone.db, &phone.fts, phone.git, world.kept, 7);
  });
  fs::rename(world.dir / "server/phone-home.git", world.dir / "server/away.git");
  CHECK_THROWS(laptop.use_as_home(world.other));
  CHECK(laptop.is_home(world.kept));
  fs::rename(world.dir / "server/away.git", world.dir / "server/phone-home.git");
  CHECK_THROWS_AS(laptop.use_as_home(world.other), contract::Conflict);
  CHECK(laptop.is_home(world.kept));
  world.everybody_syncs();
  world.check_one_home(world.kept, {"Laptop's card", "Milk", "Shopping", "Welcome to Holder"});
}

TEST_CASE(
    "Homes that became part of each other settle on one of them",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  phone.open(laptop.file_of(world.kept));
  phone.sync(world.kept);
  laptop.open(phone.file_of(world.other));
  laptop.sync(world.other);
  // Both at once: each has merged before it has seen what the other did.
  const auto copy = [&](const char* from, const char* to) {
    fs::remove_all(world.dir / "server" / to);
    fs::copy(world.dir / "server" / from, world.dir / "server" / to, fs::copy_options::recursive);
  };
  copy("home.git", "home-before");
  copy("phone-home.git", "phone-before");
  phone.use_as_home(world.kept);
  const auto told = world.dir / "server/phone-home.git";
  fs::rename(told, world.dir / "server/phone-told");
  fs::rename(world.dir / "server/home.git", world.dir / "server/home-told");
  copy("phone-before", "phone-home.git");
  copy("home-before", "home.git");
  laptop.use_as_home(world.other);
  CHECK(phone.is_home(world.kept));
  CHECK(laptop.is_home(world.other));
  // The phone's old Home was told first, and the laptop's note is on top of the server's copy.
  phone.sync(world.kept);
  fs::remove_all(told);
  fs::rename(world.dir / "server/phone-told", told);
  laptop.sync(world.other);
  world.everybody_syncs();
  world.check_one_home(
      std::min(world.kept, world.other),
      {"Laptop's card", "Milk", "Shopping", "Welcome to Holder"}
  );
}

TEST_CASE(
    "What is saved while a Home moves reaches the other devices",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  auto& tablet = world.tablet;
  phone.open(laptop.file_of(world.kept));
  phone.sync(world.kept);
  tablet.write(world.other, "Tablet's card");
  std::vector<std::string>
      expected{"Laptop's card", "Milk", "Shopping", "Tablet's card", "Welcome to Holder"};
  const auto tell = [&] {
    phone.use([&] {
      CHECK(holder::home::tell_other_devices(phone.db, &phone.fts, phone.git, world.kept, 7));
    });
  };

  SECTION("While the network is slow") {
    const auto network = std::make_shared<SlowNetwork>();
    holder::git::RealGitOps git;
    git.set_remote_git(network);
    holder_context busy{phone.db, phone.fts, &git};
    busy.registry_path = phone.context.registry_path;
    busy.projects_root = phone.context.projects_root;
    busy.data_dir = phone.context.data_dir;
    int written = 0;
    network->after_push = [&] {
      if (written == 4 || !phone.stored(world.other)) return;
      const auto title = "Late " + std::to_string(++written);
      phone.write(world.other, title);
      expected.push_back(title);
    };
    phone.use([&] {
      contract::use_project_as_home(busy, world.kept);
    });
    CHECK(written == 4);
  }
  SECTION("When the server had the note already") {
    tell();
    phone.write(world.other, "Late");
    expected.emplace_back("Late");
    // A new start doesn't wait for the network, so this has to come later.
    phone.sync(world.other);
    phone.write(world.other, "Later");
    expected.emplace_back("Later");
    phone.use([&] {
      contract::ensure_home_project(phone.context);
    });
    CHECK(phone.is_home(world.other));
  }
  SECTION("When it was stopped halfway") {
    tell();
    phone.db.exec(
        "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
    );
    CHECK_THROWS(phone.use_as_home(world.kept));
    phone.write(world.other, "Late");
    expected.emplace_back("Late");
    phone.db.exec("DROP TRIGGER stuck;");
  }
  std::ranges::sort(expected);
  world.everybody_syncs();
  world.check_one_home(world.kept, expected);
}

TEST_CASE(
    "A Home with a file that isn't saved in Git stays until it is",
    "[contract][projects][home][use-home][follow-home]"
) {
  TwoSyncedHomes world;
  auto& phone = world.phone;
  phone.open(world.laptop.file_of(world.kept));
  phone.sync(world.kept);
  const fs::path root = phone.stored(world.other)->root_path;
  const auto card = root / phone.card(world.other, world.milk).rel_path;
  const auto before = holder::core::RealFs().read_file(card);
  std::ofstream(card, std::ios::app) << "\n";
  CHECK_THROWS_AS(phone.use_as_home(world.kept), contract::Conflict);
  CHECK(phone.is_home(world.other));
  // No other device was told to leave.
  world.tablet.sync(world.other);
  CHECK(world.tablet.is_home(world.other));
  CHECK_FALSE(world.tablet.stored(world.kept));
  std::ofstream(card, std::ios::binary | std::ios::trunc) << before;
  phone.use_as_home(world.kept);
  world.everybody_syncs();
  world.check_one_home(world.kept, {"Laptop's card", "Milk", "Shopping", "Welcome to Holder"});
}

TEST_CASE("Only removing another Home needs the keyring", "[contract][projects][use-home]") {
  TwoSyncedHomes world;
  auto& phone = world.phone;
  phone.open(world.laptop.file_of(world.kept));
  phone.sync(world.kept);
  const auto locked = phone.make("Locked").project_id;
  const auto plain = phone.use([&] {
    contract::NewProject request;
    request.name = "Plain";
    request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    return contract::create_project(phone.context, request).project_id;
  });
  holder::privacy::platform_keyring_set_external_provider(
      [](const auto&) -> holder::privacy::PlatformKeyringLookupResult {
        return {std::nullopt, "the keyring is locked"};
      },
      [](const auto&, const auto&, const auto&) {
        return std::optional<std::string>("locked");
      },
      [](const auto&) {
        return std::optional<std::string>("locked");
      }
  );
  const auto remove_while_locked = [&](const std::string& id) {
    contract::delete_project(phone.context, id);
  };
  {
    holder::test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", "");
    holder::test::unset_env_var("HOLDER_TEST_KEYSTORE_DIR");
    CHECK_NOTHROW(remove_while_locked(locked));
    CHECK_NOTHROW(remove_while_locked(plain));
    CHECK_THROWS_AS(remove_while_locked(world.kept), contract::KeyringUnavailable);
  }
  holder::privacy::platform_keyring_clear_external_provider();
  CHECK_FALSE(phone.stored(locked));
  CHECK_FALSE(phone.stored(plain));
  CHECK(phone.stored(world.kept));
  phone.use([&] {
    contract::delete_project(phone.context, world.kept);
  });
  CHECK_FALSE(phone.stored(world.kept));
}

TEST_CASE(
    "A Home isn't removed if it became this device's meanwhile",
    "[contract][projects][use-home]"
) {
  World world;
  auto& phone = world.phone;
  const auto home = world.synced_home();
  phone.open(world.laptop.file_of(home));
  phone.sync(home);
  const auto own = fs::path(phone.stored(phone.first_home)->root_path);
  const auto chosen = fs::path(phone.stored(home)->root_path);
  phone.use([&] {
    // As use_home does while it switches.
    auto switching = holder::home::hold_project_list();
    auto removed = std::async(std::launch::async, [&] {
      contract::delete_project(phone.context, home);
    });
    // Long enough to get as far as waiting for the lock. If not, this can't fail.
    CHECK(removed.wait_for(std::chrono::milliseconds(300)) == std::future_status::timeout);
    fs::remove(own / holder::home::kThisDevicesHomePath);
    std::ofstream(chosen / holder::home::kThisDevicesHomePath, std::ios::binary) << home;
    switching.unlock();
    CHECK_THROWS_AS(removed.get(), contract::Conflict);
  });
  CHECK(phone.is_home(home));
}
