// A lost phone's backup is restored on a new one, and then its person's real Home arrives.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardFrontMatter.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "home/Home.h"
#include "home/RestoredCards.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Fs.h"
#include "platform/Migrations.h"
#include "project/ProjectRepo.h"
#include "project/RestoredBackups.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
namespace fs = std::filesystem;
using Titles = std::multiset<std::string>;

// Each has its own keyring and database.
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

  std::string write(
      const std::string& home,
      const std::string& title,
      const std::string& text = "text",
      std::optional<std::string> parent = {}
  ) {
    return use([&] {
      contract::NewCard card;
      card.title = title;
      card.content = text;
      card.parent_card_id = std::move(parent);
      return contract::create_card(context, home, card).card_id;
    });
  }

  void edit(const std::string& home, const std::string& card, const std::string& text) {
    use([&] {
      contract::CardUpdate change;
      change.content = text;
      change.base_revision = contract::get_card(context, home, card).revision;
      contract::update_card(context, home, card, change);
    });
  }

  void rename(const std::string& home, const std::string& card, const std::string& title) {
    use([&] {
      contract::CardUpdate change;
      change.title = title;
      change.base_revision = contract::get_card(context, home, card).revision;
      contract::update_card(context, home, card, change);
    });
  }

  void trash(const std::string& home, const std::string& card) {
    use([&] {
      contract::trash_card(context, home, card, contract::TrashCardChildren::Promote);
    });
  }

  void link(const std::string& home, const std::string& from, const std::string& to) {
    use([&] {
      contract::NewLink link;
      link.target_type = contract::NewLinkTargetType::Card;
      link.target_id = to;
      link.kind = "ref";
      contract::add_card_link(context, home, from, link);
    });
  }

  contract::Card read(const std::string& home, const std::string& card) {
    return use([&] {
      return contract::get_card(context, home, card);
    });
  }

  std::set<std::string> links(const std::string& home, const std::string& card) {
    std::set<std::string> out;
    for (const auto& link : use([&] {
           return contract::list_card_links(context, home, card, false);
         }))
      out.insert(link.target_id);
    return out;
  }

  bool in_trash(const std::string& card) {
    const auto found = holder::card::CardRepo(db).get(card);
    return found && found->deleted_at;
  }

  Titles titles(const std::string& home) {
    Titles out;
    for (const auto& card : holder::card::CardRepo(db).list_all(home))
      if (!card.deleted_at) out.insert(card.title);
    return out;
  }

  void sync(const std::string& home) {
    const auto result = use([&] {
      return holder::sync::run_project_sync(
          db,
          &fts,
          git,
          home,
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
    INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  }

  std::string recovery_file(const std::string& home) {
    return use([&] {
      contract::RecoveryTokenExportRequest request;
      request.pin = "velvet badger lantern";
      request.purpose = contract::RecoveryTokenExportRequestPurpose::Recover;
      return contract::export_project_recovery_token(context, home, request).recovery_token;
    });
  }

  void open(const std::string& file) {
    use([&] {
      contract::import_recovery_token_global(
          context,
          {.pin = "velvet badger lantern", .recovery_token = file}
      );
    });
  }

  void use_as_home(const std::string& home) {
    use([&] {
      contract::use_project_as_home(context, home);
    });
  }

  contract::BackupRestore back_up(const std::string& home) {
    return use([&] {
      contract::BackupRestore out;
      out.project_name = "Home";
      out.privacy_mode = contract::BackupRestorePrivacyMode::EncryptedGit;
      out.is_home = true;
      out.commit_message = "Restored from a backup";
      const auto page = contract::read_recovery_snapshot(context, home, std::nullopt, 500);
      REQUIRE_FALSE(page.next_cursor);
      for (const auto& line : page.lines)
        out.snapshot += line + "\n";
      out.commit = page.commit;
      out.synced_commit = page.synced_commit;
      return out;
    });
  }

  contract::RestoredBackup restore(const contract::BackupRestore& backup) {
    return use([&] {
      return contract::restore_backup(context, backup);
    });
  }
};

// A laptop and a phone with the same Home, on a server.
struct World {
  fs::path dir = holder::test::make_temp_dir();
  Device laptop{dir / "laptop"};
  Device lost{dir / "lost"};
  std::string home = laptop.first_home;
  std::string shopping, milk, old, plan, clash;

  World() {
    const auto server = (dir / "home.git").generic_string();
    git_repository* made = nullptr;
    REQUIRE(git_repository_init(&made, server.c_str(), 1) == 0);
    git_repository_free(made);
    shopping = laptop.write(home, "Shopping", "eggs\n\nflour\n\nbread\n");
    milk = laptop.write(home, "Milk", "two pints");
    old = laptop.write(home, "Old");
    plan = laptop.write(home, "Plan", "first plan");
    clash = laptop.write(home, "Clash", "as it was");
    laptop.use([&] {
      contract::ProjectUpdate update;
      update.git_remote_url = server;
      contract::update_project(laptop.context, home, update);
    });
    laptop.sync(home);
    lost.open(laptop.recovery_file(home));
    lost.use_as_home(home);
    lost.sync(home);
  }

  // The new phone gets the real Home, and everybody syncs.
  void arrives(Device& found) {
    found.open(laptop.recovery_file(home));
    found.use_as_home(home);
    REQUIRE(found.use([&] {
      return holder::home::is_home(*holder::project::ProjectRepo(found.db).get(home));
    }));
    CHECK_FALSE(holder::project::ProjectRepo(found.db).get(found.first_home));
    found.sync(home);
    laptop.sync(home);
    found.sync(home);
    CHECK(found.titles(home) == laptop.titles(home));
  }
};

const Titles kAll{"Welcome to Holder", "Shopping", "Milk", "Old", "Plan", "Clash"};

Titles with(Titles titles, const Titles& more) {
  titles.insert(more.begin(), more.end());
  return titles;
}

} // namespace

TEST_CASE("A backup that had synced adds nothing to the real Home", "[restored-home]") {
  World world;
  auto& [dir, laptop, lost, home, shopping, milk, old, plan, clash] = world;
  lost.edit(home, plan, "second plan");
  lost.sync(home);
  const auto backup = lost.back_up(home);
  REQUIRE(backup.commit == backup.synced_commit);
  // Since then, on the laptop.
  laptop.sync(home);
  laptop.edit(home, milk, "one pint");
  laptop.trash(home, old);
  laptop.sync(home);

  Device found(dir / "found");
  CHECK(found.restore(backup).added_cards == 5);
  CHECK(found.titles(found.first_home) == kAll);
  auto expected = kAll;
  expected.erase("Old");

  SECTION("nothing was done with it") {
    world.arrives(found);
    CHECK(laptop.titles(home) == expected);
    CHECK(laptop.read(home, milk).content == "one pint");
    CHECK(laptop.in_trash(old));
    CHECK(found.in_trash(old));
    // Nor does it when it's restored again.
    CHECK(found.restore(backup).added_cards == 0);
  }

  SECTION("its cards were used on the new phone first") {
    found.write(found.first_home, "New here");
    found.edit(found.first_home, shopping, "eggs\n\nflour\n\nrye bread\n");
    laptop.edit(home, shopping, "six eggs\n\nflour\n\nbread\n");
    laptop.sync(home);
    // It says again what it did before the backup.
    found.edit(found.first_home, plan, "first plan");
    // Changed, and then changed back: nothing new, so the laptop's is kept.
    found.edit(found.first_home, milk, "three pints");
    found.edit(found.first_home, milk, "two pints");
    found.trash(found.first_home, clash);
    world.arrives(found);
    expected.erase("Clash");
    CHECK(laptop.titles(home) == with(expected, {"New here"}));
    CHECK(laptop.read(home, shopping).content == "six eggs\n\nflour\n\nrye bread\n");
    CHECK(laptop.read(home, plan).content == "first plan");
    CHECK(laptop.in_trash(clash));
    CHECK(laptop.read(home, milk).content == "one pint");
  }
}

TEST_CASE("What a lost phone hadn't synced is added to the real Home", "[restored-home]") {
  World world;
  auto& [dir, laptop, lost, home, shopping, milk, old, plan, clash] = world;
  lost.edit(home, shopping, "eggs\n\nflour\n\nrye bread\n");
  lost.edit(home, clash, "from the phone");
  lost.link(home, plan, milk);
  const auto train = lost.write(home, "On the train", "an idea", plan);
  lost.trash(home, old);
  auto backup = lost.back_up(home);
  REQUIRE(backup.commit != backup.synced_commit);

  laptop.rename(home, shopping, "Groceries");
  laptop.edit(home, shopping, "six eggs\n\nflour\n\nbread\n");
  laptop.edit(home, clash, "from the laptop");
  laptop.edit(home, milk, "one pint");
  laptop.sync(home);

  Device found(dir / "found");
  const auto check = [&] {
    const Titles expected{
        "Welcome to Holder",
        "Groceries",
        "Milk",
        "Old", // A backup can't say that it was deleted.
        "Plan",
        "Clash",
        "On the train"
    };
    for (auto* device : {&laptop, &found}) {
      auto titles = device->titles(home);
      // Both versions are kept.
      const auto copy = std::ranges::find_if(titles, [](const auto& title) {
        return title.starts_with("Clash") && title != "Clash";
      });
      REQUIRE(copy != titles.end());
      titles.erase(copy);
      CHECK(titles == expected);
      CHECK(device->read(home, shopping).content == "six eggs\n\nflour\n\nrye bread\n");
      CHECK(device->read(home, milk).content == "one pint");
      CHECK(device->read(home, train).parent_card_id == plan);
      CHECK(device->links(home, plan) == std::set<std::string>{milk});
      std::set<std::string> clashing;
      for (const auto& card : holder::card::CardRepo(device->db).list_all(home))
        if (card.title.starts_with("Clash"))
          clashing.insert(device->read(home, card.card_id).content);
      CHECK(clashing == std::set<std::string>{"from the phone", "from the laptop"});
    }
  };

  SECTION("restored before the real Home arrives") {
    found.restore(backup);
    world.arrives(found);
    check();
    // Nor does it add anything when it's restored again.
    found.edit(home, train, "a better idea");
    CHECK(found.restore(backup).added_cards == 0);
    CHECK(found.read(home, train).content == "a better idea");
  }

  SECTION("stopped in the middle") {
    found.restore(backup);
    found.open(laptop.recovery_file(home));
    found.db.exec(
        "CREATE TRIGGER stuck BEFORE DELETE ON projects BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
    );
    CHECK_THROWS(found.use_as_home(home));
    found.db.exec("DROP TRIGGER stuck;");
    world.arrives(found);
    check();
  }
}

TEST_CASE("A backup that was cut short takes nothing away", "[restored-home]") {
  World world;
  auto& [dir, laptop, lost, home, shopping, milk, old, plan, clash] = world;
  lost.link(home, plan, milk);
  const auto step = lost.write(home, "Step", "one", plan);
  lost.link(home, step, old);
  lost.sync(home);
  lost.edit(home, step, "two");
  auto backup = lost.back_up(home);
  // Only the latest card fitted.
  std::istringstream lines(backup.snapshot);
  std::string kept;
  for (std::string line; std::getline(lines, line);)
    if (const auto row = nlohmann::json::parse(line);
        row.contains("card") && row["card"]["card_id"] == step)
      kept = line + "\n";
  REQUIRE_FALSE(kept.empty());
  backup.snapshot = kept;

  Device found(dir / "found");
  CHECK(found.restore(backup).added_cards == 1);
  CHECK_FALSE(found.read(found.first_home, step).parent_card_id);
  world.arrives(found);
  CHECK(laptop.titles(home) == with(kAll, {"Step"}));
  CHECK(laptop.read(home, step).content == "two");
  CHECK(laptop.read(home, step).parent_card_id == plan);
  CHECK(laptop.links(home, step) == std::set<std::string>{old});
}

TEST_CASE("A backup that can't be compared replaces nothing", "[restored-home]") {
  World world;
  auto& [dir, laptop, lost, home, shopping, milk, old, plan, clash] = world;
  lost.edit(home, plan, "the phone's plan");
  lost.link(home, plan, milk);
  auto backup = lost.back_up(home);
  backup.commit = std::nullopt;
  backup.synced_commit = std::string(40, '1');
  laptop.edit(home, plan, "the laptop's plan");
  laptop.edit(home, milk, "one pint");
  laptop.sync(home);

  Device found(dir / "found");
  found.restore(backup);
  world.arrives(found);
  CHECK(laptop.titles(home) == with(kAll, {"Plan"}));
  CHECK(laptop.read(home, plan).content == "the laptop's plan");
  CHECK(laptop.read(home, milk).content == "one pint");
  for (const auto& card : holder::card::CardRepo(laptop.db).list_all(home))
    if (card.title == "Plan" && card.card_id != plan) {
      CHECK(laptop.read(home, card.card_id).content == "the phone's plan");
      CHECK(laptop.links(home, card.card_id) == std::set<std::string>{milk});
    }
}

TEST_CASE("The real Home can wait to be used", "[restored-home]") {
  World world;
  auto& [dir, laptop, lost, home, shopping, milk, old, plan, clash] = world;
  lost.edit(home, plan, "the phone's plan");
  const auto backup = lost.back_up(home);
  Device found(dir / "found");
  found.restore(backup);
  found.open(laptop.recovery_file(home));
  // It's here, and syncs, but the cards are still those of the device's own Home.
  found.sync(home);
  CHECK(found.titles(home).empty());
  CHECK(found.titles(found.first_home) == kAll);
  CHECK(found.read(found.first_home, plan).content == "the phone's plan");
  // Holder starts with a new database.
  found.use([&] {
    holder::platform::DatabaseRebuildRequest request;
    request.database_path = dir / "rebuilt.db";
    request.backup_root = dir / "backups";
    request.durable_ownership_ready = true;
    request.schema_sql = holder::core::RealFs().read_file(SCHEMA_SQL_PATH);
    request.expected_schema_version = holder::platform::Migrations::latest_schema_version;
    for (const auto& project : holder::project::ProjectRepo(found.db).list())
      request.project_roots.emplace_back(project.root_path);
    const auto report = holder::platform::rebuild_database_projection(request);
    CHECK(report.projects == 2);
    CHECK(report.cards == kAll.size());
  });
  CHECK(found.titles(found.first_home) == kAll);
  world.arrives(found);
  CHECK(laptop.titles(home) == kAll);
  CHECK(laptop.read(home, plan).content == "the phone's plan");
}

TEST_CASE("Only what a backup holds is changed in a card", "[restored-home]") {
  const auto parse = [](const std::string& text) {
    return holder::core::parse_card_file(text);
  };
  const std::string id = "0190a5b6-0000-7000-8000-000000000001";
  const auto file = [&](const std::string& fields, const std::string& body) {
    return parse("---\ncard_id: " + id + "\ntitle: Plan\n" + fields + "---\n\n" + body);
  };
  const holder::home::IsThere nothing = [](const auto&, const auto&) {
    return false;
  };
  const auto then = file("colour: blue\nupdated_at: 5\n", "one");
  const auto same = file("updated_at: 3\n", "one");
  CHECK(holder::home::says_the_same(same, then, nothing));
  const auto changed = file("updated_at: 9\n", "two");
  CHECK_FALSE(holder::home::says_the_same(changed, then, nothing));
  const auto out = holder::core::render_card_file(holder::home::laid_over(changed, then, nothing));
  CHECK(out.find("colour: blue") != std::string::npos);
  CHECK(out.find("two") != std::string::npos);
}
