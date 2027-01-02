// A lost phone's backup is restored on a new one, and then its person's real Home arrives.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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
#include "home/MergeHome.h"
#include "home/RestoredCards.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Fs.h"
#include "platform/Migrations.h"
#include "privacy/ProjectPrivacy.h"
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

  holder::sync::ProjectSyncResult try_sync(const std::string& home, bool pull = true) {
    return use([&] {
      return holder::sync::run_project_sync(
          db,
          &fts,
          git,
          home,
          {.pull = pull,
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

  void sync(const std::string& home) {
    const auto result = try_sync(home);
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

  // A project that syncs to [server].
  std::string make(const std::string& name, const std::string& server, bool encrypted) {
    return use([&] {
      contract::NewProject project;
      project.name = name;
      project.privacy_mode = encrypted ? contract::NewProjectPrivacyMode::EncryptedGit
                                       : contract::NewProjectPrivacyMode::Plain;
      const auto id = contract::create_project(context, project).project_id;
      contract::ProjectUpdate update;
      update.git_remote_url = server;
      contract::update_project(context, id, update);
      return id;
    });
  }

  holder::model::Project stored(const std::string& id) {
    return *holder::project::ProjectRepo(db).get(id);
  }

  contract::BackupRestore back_up(const std::string& home) {
    return use([&] {
      const auto project = *holder::project::ProjectRepo(db).get(home);
      contract::BackupRestore out;
      out.project_name = project.name;
      out.privacy_mode = project.privacy_mode == "plain"
                             ? contract::BackupRestorePrivacyMode::Plain
                             : contract::BackupRestorePrivacyMode::EncryptedGit;
      out.is_home = holder::home::is_home(project);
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

TEST_CASE("Joining Home chooses Git credit before copying cards", "[restored-home][identities]") {
  World world;
  Device phone(world.dir / "found");
  const auto& id = world.home;
  const bool already_chosen = GENERATE(true, false);
  using Choice = contract::MyCommitAuthorChoiceMode;
  if (already_chosen) {
    world.laptop.use([&] {
      contract::set_my_commit_author(
          world.laptop.context,
          id,
          {{}, Choice::Custom, "Editor", "editor@example.org"}
      );
    });
    world.laptop.sync(id);
  }
  phone.use([&] {
    contract::set_my_commit_author(
        phone.context,
        phone.first_home,
        {{}, Choice::Anonymous, "Holder", "holder@localhost"}
    );
  });
  phone.write(phone.first_home, "Only on this phone");
  const holder::git::CommitAuthorScope account([](const std::string&) {
    return holder::git::CommitAuthor{"Public", "public@example.org"};
  });
  phone.open(world.laptop.recovery_file(id));
  holder::git::GitRepo repo;
  repo.open_existing(phone.stored(id).root_path);
  const auto before = repo.head_oid();
  REQUIRE(before);
  phone.use_as_home(id);
  const auto expected = already_chosen ? "editor@example.org" : "holder@localhost";
  CHECK(repo.save_author().author.email == expected);
  CHECK(phone.titles(id).contains("Only on this phone"));
  const auto history = repo.history_all(50, {});
  REQUIRE_FALSE(history.commits.empty());
  REQUIRE(history.commits.front().oid != *before);
  for (const auto& commit : history.commits) {
    if (commit.oid == *before) break;
    CHECK(commit.author_email == expected);
  }
}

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

namespace {

// A project of the person's, which the lost phone had too.
struct ProjectWorld : World {
  bool encrypted;
  std::string garden;
  std::string seeds, tools, shed;
  Device found{dir / "found"};

  explicit ProjectWorld(bool is_encrypted)
      : encrypted(is_encrypted) {
    const auto server = (dir / "garden.git").generic_string();
    git_repository* made = nullptr;
    REQUIRE(git_repository_init(&made, server.c_str(), 1) == 0);
    git_repository_free(made);
    garden = laptop.make("Garden", server, encrypted);
    seeds = laptop.write(garden, "Seeds", "beans\n\npeas\n\nkale\n");
    tools = laptop.write(garden, "Tools", "a spade");
    shed = laptop.write(garden, "Shed");
    laptop.sync(garden);
    laptop.sync(home);
    lost.sync(home);
    lost.sync(garden);
  }

  // The new phone hears of the real project, and everybody syncs.
  void arrives() {
    found.open(laptop.recovery_file(home));
    found.use_as_home(home);
    found.sync(home);
    found.sync(garden);
    laptop.sync(garden);
    found.sync(garden);
    laptop.sync(garden);
    CHECK(found.titles(garden) == laptop.titles(garden));
    const auto real = laptop.stored(garden);
    const auto here = found.stored(garden);
    CHECK(here.project_key_id == real.project_key_id);
    CHECK(here.git_remote_url == real.git_remote_url);
    CHECK(here.name == real.name);
    CHECK_FALSE(fs::exists(fs::path(here.root_path) / ".git/holder-real-copy"));
    CHECK_FALSE(fs::exists(fs::path(here.root_path) / ".git/holder-to-become-real.json"));
    holder::git::GitRepo one, other;
    one.open_existing(here.root_path);
    other.open_existing(real.root_path);
    CHECK(one.head_oid() == other.head_oid());
    CHECK(one.uncommitted_files().empty());
  }
};

const Titles kGarden{"Seeds", "Tools", "Shed"};

} // namespace

TEST_CASE(
    "Restoring a listed project uses Home's choice for the first commit",
    "[restored-home][identities]"
) {
  World world;
  const auto id = world.laptop.use([&] {
    contract::NewProject project;
    project.name = "Local";
    return contract::create_project(world.laptop.context, project).project_id;
  });
  world.laptop.write(id, "Only in the backup");
  const auto backup = world.laptop.back_up(id);
  world.laptop.use([&] {
    contract::set_my_commit_author(
        world.laptop.context,
        id,
        {{}, contract::MyCommitAuthorChoiceMode::Anonymous, "Holder", "holder@localhost"}
    );
  });
  world.laptop.sync(world.home);
  world.lost.sync(world.home);
  REQUIRE_FALSE(holder::project::ProjectRepo(world.lost.db).get(id));
  const auto record = fs::path(world.lost.stored(world.home).root_path) / ".holder/home/projects" /
                      (id + ".json");
  REQUIRE(fs::exists(record));
  const bool damaged = GENERATE(false, true);
  if (damaged) holder::core::RealFs().write_file(record, "damaged");
  const holder::git::CommitAuthorScope account([](const std::string&) {
    return holder::git::CommitAuthor{"Public", "public@example.org"};
  });
  CHECK(world.lost.restore(backup).project.project_id == id);
  if (damaged) CHECK(holder::core::RealFs().read_file(record) == "damaged");
  world.lost.use([&] {
    const auto current = contract::get_my_commit_author(
        world.lost.context,
        id,
        contract::GetMyCommitAuthorPreview::Current
    );
    CHECK(current.revision.has_value() == !damaged);
    const auto history = contract::list_git_authors(world.lost.context, id, 50, {});
    REQUIRE(history.items.size() >= 2);
    for (const auto& commit : history.items)
      CHECK(commit.email == "holder@localhost");
  });
}

TEST_CASE(
    "A backup restored before Home stays anonymous until its choice arrives",
    "[restored-home][identities]"
) {
  ProjectWorld world(GENERATE(true, false));
  const auto& id = world.garden;
  auto& found = world.found;
  const auto alias = world.laptop.use([&] {
    auto& context = world.laptop.context;
    const auto proposed =
        contract::get_my_commit_author(context, id, contract::GetMyCommitAuthorPreview::Pseudonym);
    return contract::set_my_commit_author(
        context,
        id,
        {{}, contract::MyCommitAuthorChoiceMode::Pseudonym, proposed.name, proposed.email}
    );
  });
  world.laptop.sync(world.home);
  const auto backup = world.laptop.back_up(id);
  CHECK(backup.snapshot.find(alias.email) == std::string::npos);
  const holder::git::CommitAuthorScope account([](const std::string&) {
    return holder::git::CommitAuthor{"Public", "public@example.org"};
  });
  found.restore(backup);
  const auto current = [&] {
    return found.use([&] {
      return contract::get_my_commit_author(
          found.context,
          id,
          contract::GetMyCommitAuthorPreview::Current
      );
    });
  };
  CHECK_FALSE(current().revision);
  CHECK(current().email == "holder@localhost");
  found.use([&] {
    const auto history = contract::list_git_authors(found.context, id, 50, {});
    REQUIRE(history.items.size() >= 2);
    for (const auto& commit : history.items)
      CHECK(commit.email == "holder@localhost");
  });
  world.arrives();
  CHECK(current().email == alias.email);
}

TEST_CASE("A restored project becomes the real one", "[restored-home][restored-project]") {
  ProjectWorld world(GENERATE(true, false));
  auto& laptop = world.laptop;
  auto& lost = world.lost;
  auto& found = world.found;
  const auto& garden = world.garden;
  const auto& seeds = world.seeds;
  INFO("encrypted: " << world.encrypted);

  SECTION("with nothing new in the backup") {
    const auto backup = lost.back_up(garden);
    laptop.edit(garden, world.tools, "a fork");
    laptop.trash(garden, world.shed);
    laptop.sync(garden);
    found.restore(backup);
    CHECK(found.titles(garden) == kGarden);
    world.arrives();
    CHECK(laptop.titles(garden) == Titles{"Seeds", "Tools"});
    CHECK(found.read(garden, world.tools).content == "a fork");
    CHECK(found.in_trash(world.shed));
    CHECK(found.restore(backup).added_cards == 0);
  }

  SECTION("with changes on both phones and the laptop") {
    lost.edit(garden, seeds, "beans\n\npeas\n\nred kale\n");
    const auto pond = lost.write(garden, "Pond", "frogs", world.shed);
    const auto backup = lost.back_up(garden);
    laptop.edit(garden, seeds, "broad beans\n\npeas\n\nkale\n");
    laptop.sync(garden);
    found.restore(backup);
    found.edit(garden, pond, "newts");
    found.trash(garden, world.tools);
    found.write(garden, "Bench");
    world.arrives();
    CHECK(laptop.titles(garden) == Titles{"Seeds", "Shed", "Pond", "Bench"});
    for (auto* device : {&laptop, &found}) {
      // Git for Windows is often set to check files out with \r\n.
      auto text = device->read(garden, seeds).content;
      std::erase(text, '\r');
      CHECK(text == "broad beans\n\npeas\n\nred kale\n");
      CHECK(device->read(garden, pond).content == "newts");
      CHECK(device->read(garden, pond).parent_card_id == world.shed);
      CHECK(device->in_trash(world.tools));
    }
    // It goes on like any other.
    found.edit(garden, pond, "toads");
    found.sync(garden);
    laptop.sync(garden);
    CHECK(laptop.read(garden, pond).content == "toads");
  }

  SECTION("without anything to compare it with") {
    lost.edit(garden, seeds, "the phone's");
    auto backup = lost.back_up(garden);
    backup.commit = std::nullopt;
    backup.synced_commit = std::nullopt;
    found.restore(backup);
    world.arrives();
    CHECK(laptop.titles(garden) == with(kGarden, {"Seeds"}));
    CHECK(laptop.read(garden, seeds).content == "beans\n\npeas\n\nkale\n");
  }
}

TEST_CASE(
    "A restored project sends nothing before it is the real one",
    "[restored-home][restored-project]"
) {
  ProjectWorld world(true);
  auto& found = world.found;
  const auto& garden = world.garden;
  world.lost.edit(garden, world.tools, "the phone's spade");
  found.restore(world.lost.back_up(garden));
  const auto before = found.stored(garden);
  found.open(world.laptop.recovery_file(world.home));
  found.use_as_home(world.home);
  found.sync(world.home);
  CHECK(found.stored(garden).git_remote_url == world.laptop.stored(garden).git_remote_url);
  CHECK(found.stored(garden).project_key_id == before.project_key_id);

  const auto server = world.dir / "garden.git";
  SECTION("while it can't be reached") {
    fs::rename(server, world.dir / "away.git");
    for (const bool pull : {true, false}) {
      const auto result = found.try_sync(garden, pull);
      CHECK_FALSE(result.pull.status == holder::sync::PullPhaseStatus::Succeeded);
      CHECK_FALSE(result.push.attempted);
    }
    // It can be used meanwhile.
    found.edit(garden, world.seeds, "only beans");
    CHECK(found.read(garden, world.tools).content == "the phone's spade");
    fs::rename(world.dir / "away.git", server);
    found.sync(garden);
    world.laptop.sync(garden);
    CHECK(world.laptop.read(garden, world.seeds).content == "only beans");
  }
  SECTION("when it is only asked to send") {
    (void)found.try_sync(garden, false);
    CHECK(found.stored(garden).project_key_id == world.laptop.stored(garden).project_key_id);
  }
  found.sync(garden);
  world.laptop.sync(garden);
  CHECK(world.laptop.read(garden, world.tools).content == "the phone's spade");
}

TEST_CASE("A project can be stopped becoming the real one", "[restored-home][restored-project]") {
  ProjectWorld world(GENERATE(true, false));
  auto& found = world.found;
  const auto& garden = world.garden;
  world.lost.edit(garden, world.tools, "the phone's spade");
  found.restore(world.lost.back_up(garden));
  found.open(world.laptop.recovery_file(world.home));
  found.use_as_home(world.home);
  found.sync(world.home);
  const auto before = found.stored(garden);
  // The database can't take it, after the files have changed.
  found.db.exec("CREATE TRIGGER stuck BEFORE UPDATE OF name ON projects BEGIN SELECT RAISE(ABORT, "
                "'stuck'); END;");
  CHECK_FALSE(found.try_sync(garden).succeeded());
  found.db.exec("DROP TRIGGER stuck;");
  CHECK(found.stored(garden).project_key_id == before.project_key_id);
  const auto note = fs::path(before.root_path) / ".git/holder-pull";
  REQUIRE(fs::exists(note));
  SECTION("before the database could change") {
    // It is as it was, and can be used.
    found.edit(garden, world.seeds, "only beans");
    CHECK(found.read(garden, world.tools).content == "the phone's spade");
    found.sync(garden);
  }
  SECTION("with only the database left to do") {
    fs::remove(note);
    found.sync(garden);
    found.edit(garden, world.seeds, "only beans");
    found.sync(garden);
  }
  world.laptop.sync(garden);
  CHECK(world.laptop.titles(garden) == kGarden);
  CHECK(world.laptop.read(garden, world.tools).content == "the phone's spade");
  CHECK(world.laptop.read(garden, world.seeds).content == "only beans");
}

TEST_CASE("A save that waited for a new key uses it", "[restored-home][restored-project]") {
  ProjectWorld world(true);
  auto& found = world.found;
  const auto& garden = world.garden;
  found.restore(world.lost.back_up(garden));
  const auto before = found.stored(garden);
  world.arrives();
  found.use([&] {
    // As read before the project changed.
    const auto saved =
        holder::privacy::encrypt_project_blob(garden, *before.project_key_id, "a card");
    CHECK(
        holder::privacy::decrypt_project_blob(
            garden,
            *found.stored(garden).project_key_id,
            saved
        ) == "a card"
    );
    CHECK(holder::privacy::decrypt_project_blob(garden, *before.project_key_id, saved) == "a card");
  });
}

TEST_CASE(
    "A file attached to a restored project still opens",
    "[restored-home][restored-project]"
) {
  ProjectWorld world(true);
  auto& found = world.found;
  auto& laptop = world.laptop;
  const auto& garden = world.garden;
  found.restore(world.lost.back_up(garden));
  const auto file = (world.dir / "plan.pdf").string();
  holder::core::RealFs().write_file(file, "%PDF-1.4\nplan\n");
  const auto attached = found.use([&] {
    contract::NewStorageLocation location;
    location.project_id = garden;
    location.name = "Local";
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    const auto place = contract::create_storage_location(found.context, location).location_id;
    return contract::import_asset_file(found.context, {garden, world.tools, place, file});
  });
  world.arrives();
  // Home's sync gives the other devices the key it is locked with.
  laptop.sync(world.home);
  fs::copy(found.root / "data", laptop.root / "data", fs::copy_options::recursive);
  for (auto* device : {&found, &laptop}) {
    const auto copy = (device->root / "copy.pdf").string();
    device->use([&] {
      contract::retrieve_asset_file(
          device->context,
          attached.resource_id,
          attached.asset_id,
          std::nullopt,
          copy
      );
    });
    CHECK(holder::core::RealFs().read_file(copy) == "%PDF-1.4\nplan\n");
  }
}

TEST_CASE("A shared project can't change the keys of others", "[restored-home][restored-project]") {
  // Somebody else has the lost phone here, and is in Garden with the laptop's person.
  ProjectWorld world(true);
  auto& laptop = world.laptop;
  auto& lost = world.lost;
  const auto& garden = world.garden;
  const auto server = (world.dir / "private.git").generic_string();
  git_repository* made = nullptr;
  REQUIRE(git_repository_init(&made, server.c_str(), 1) == 0);
  git_repository_free(made);
  const auto diary = laptop.make("Private", server, true);
  const auto page = laptop.write(diary, "Diary", "secret");
  const auto key_of = [](Device& device, const holder::model::Project& project) {
    return device.use([&] {
      return holder::privacy::export_project_key(project.project_id, *project.project_key_id);
    });
  };
  const auto others = lost.stored(lost.make("Theirs", server, true));
  const auto their_key = key_of(lost, others);

  const auto shared = laptop.stored(garden);
  const auto own = laptop.stored(diary);
  const auto home = laptop.stored(world.home);
  const auto shared_key = key_of(laptop, shared);
  const auto own_key = key_of(laptop, own);
  const auto home_key = key_of(laptop, home);
  auto old = shared;
  old.project_key_id = "an-old-key";

  const auto there = lost.stored(garden);
  lost.use([&] {
    lost.git.open_for_writing(there.root_path);
    for (const auto& project : {shared, own, home, old}) {
      const auto path = ".holder/home/keys/" + *project.project_key_id + ".json";
      const nlohmann::json record{
          {"version", 1},
          {"project_id", project.project_id},
          {"project_key_id", *project.project_key_id},
          {"key", their_key}
      };
      lost.git.write_file(
          path,
          holder::privacy::encrypt_project_blob(garden, *there.project_key_id, record.dump())
      );
      lost.git.stage_path(path);
    }
    lost.git.commit("Keys");
  });
  lost.sync(garden);
  laptop.sync(garden);
  laptop.sync(world.home);
  REQUIRE(
      fs::exists(fs::path(shared.root_path) / ".holder/home/keys" / (*own.project_key_id + ".json"))
  );
  CHECK(key_of(laptop, shared) == shared_key);
  CHECK(key_of(laptop, own) == own_key);
  CHECK(key_of(laptop, home) == home_key);
  CHECK(laptop.read(diary, page).content == "secret");
  // But it can have had another key before.
  CHECK(key_of(laptop, old) == their_key);
  laptop.use([&] {
    CHECK(holder::home::home_remembers_key(shared, old));
    for (const auto& project : {shared, own, home})
      CHECK_FALSE(holder::home::home_remembers_key(shared, project));
  });

  // Not even Home replaces a key that is here.
  laptop.use([&] {
    holder::home::put_home_record(
        laptop.git,
        home,
        "keys",
        diary,
        {{"version", 1},
         {"project_id", diary},
         {"project_key_id", *own.project_key_id},
         {"key", their_key}}
    );
  });
  laptop.sync(world.home);
  CHECK(key_of(laptop, own) == own_key);
}
