// Bringing a project back from a device's backup, on a device that may or may not have it.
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
#include "git/GitRepo.h"
#include "home/Home.h"
#include "identity/IdentityStore.h"
#include "project/ProjectRepo.h"
#include "project/RestoredBackups.h"
#include "resource/LocationStore.h"
#include "resource/ResourceStore.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

namespace contract = holder::contract;
namespace fs = std::filesystem;

// Each has its own keyring and database.
struct Device {
  fs::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string home;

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
    home = use([&] {
      return contract::ensure_home_project(context).project->project_id;
    });
  }

  holder::model::Project stored(const std::string& id) {
    return *holder::project::ProjectRepo(db).get(id);
  }

  std::string make(const std::string& name, bool encrypted = true) {
    return use([&] {
      contract::NewProject request;
      request.name = name;
      request.privacy_mode = encrypted ? contract::NewProjectPrivacyMode::EncryptedGit
                                       : contract::NewProjectPrivacyMode::Plain;
      return contract::create_project(context, request).project_id;
    });
  }

  std::string write(
      const std::string& project,
      const std::string& title,
      const std::string& content = "body",
      std::optional<std::string> parent = {}
  ) {
    return use([&] {
      contract::NewCard card;
      card.title = title;
      card.content = content;
      card.parent_card_id = std::move(parent);
      return contract::create_card(context, project, card).card_id;
    });
  }

  void edit(const std::string& project, const std::string& card, const std::string& content) {
    use([&] {
      contract::CardUpdate change;
      change.overwrite = true;
      change.content = content;
      return contract::update_card(context, project, card, change);
    });
  }

  void link(
      const std::string& project,
      const std::string& from,
      const std::string& to,
      std::optional<std::string> target_project = {}
  ) {
    use([&] {
      contract::NewLink link;
      link.target_type = contract::NewLinkTargetType::Card;
      link.target_id = to;
      link.kind = "ref";
      link.target_project_id = std::move(target_project);
      contract::add_card_link(context, project, from, link);
      return 0;
    });
  }

  contract::BackupRestore back_up(const std::string& project) {
    return use([&] {
      const auto about = contract::get_project(context, project);
      contract::BackupRestore out;
      out.project_name = about.name;
      out.privacy_mode = about.privacy_mode == contract::ProjectPrivacyMode::Plain
                             ? contract::BackupRestorePrivacyMode::Plain
                             : contract::BackupRestorePrivacyMode::EncryptedGit;
      out.is_home = about.is_home;
      out.commit_message = "Restored from a backup";
      std::optional<std::string> cursor;
      bool first = true;
      do {
        const auto page = contract::read_recovery_snapshot(context, project, cursor, 2);
        for (const auto& line : page.lines)
          out.snapshot += line + "\n";
        if (first) out.synced_commit = page.synced_commit;
        first = false;
        out.commit = page.commit;
        cursor = page.next_cursor;
      } while (cursor);
      return out;
    });
  }

  contract::RestoredBackup restore(const contract::BackupRestore& backup) {
    return use([&] {
      return contract::restore_backup(context, backup);
    });
  }

  contract::Card read(const std::string& project, const std::string& card) {
    return use([&] {
      return contract::get_card(context, project, card);
    });
  }

  std::vector<contract::CardListItem> cards(const std::string& project) {
    return use([&] {
      return contract::list_cards(
                 context,
                 project,
                 std::nullopt,
                 std::nullopt,
                 contract::ListCardsOrder::SortKeyAsc,
                 100,
                 std::nullopt,
                 false,
                 false,
                 std::nullopt
      )
          .items;
    });
  }

  std::multiset<std::string> titles(const std::string& project) {
    std::multiset<std::string> out;
    for (const auto& card : cards(project))
      out.insert(card.title);
    return out;
  }

  std::size_t projects() { return holder::project::ProjectRepo(db).list().size(); }

  std::string head(const std::string& project) {
    holder::git::GitRepo repo;
    repo.open_existing(stored(project).root_path);
    return *repo.head_oid();
  }
};

using Titles = std::multiset<std::string>;

} // namespace

TEST_CASE("A project comes back from a backup with the IDs it had", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  const auto garden = lost.make("Garden");
  const auto beds = lost.write(garden, "Beds");
  const auto beans = lost.write(garden, "Beans", "Runner beans", beds);
  lost.link(garden, beans, beds);
  const auto diary = lost.write(lost.home, "Diary");
  lost.link(lost.home, diary, beans, garden);
  const auto backup = lost.back_up(garden);

  Device found(dir / "found");
  const auto restored = found.restore(backup);
  CHECK(restored.project.project_id == garden);
  CHECK(restored.project.name == "Garden");
  CHECK(restored.added_cards == 2);
  CHECK(found.read(garden, beans).content == "Runner beans");
  CHECK(found.read(garden, beans).parent_card_id == beds);
  const auto links = found.use([&] {
    return contract::list_card_links(found.context, garden, beans, false);
  });
  REQUIRE(links.size() == 1);
  CHECK(links[0].target_id == beds);

  const auto notes = holder::project::restored_backups(found.stored(garden));
  REQUIRE(notes.size() == 1);
  CHECK(notes[0].project_id == garden);
  CHECK(notes[0].commit == backup.commit);
  CHECK(notes[0].new_ids.empty());

  // Again: also after changes here, which stay.
  found.edit(garden, beans, "French beans");
  const auto before = found.head(garden);
  const auto count = found.projects();
  const auto again = found.restore(backup);
  CHECK(again.project.project_id == garden);
  CHECK(again.added_cards == 0);
  CHECK(found.head(garden) == before);
  CHECK(found.projects() == count);
  CHECK(found.read(garden, beans).content == "French beans");

  // And this device's own backup of it.
  CHECK(found.restore(found.back_up(garden)).added_cards == 0);
  CHECK(found.projects() == count);

  // A card in the Trash stays there. One that is nowhere comes back.
  found.use([&] {
    contract::trash_card(found.context, garden, beans, contract::TrashCardChildren::Promote);
    return 0;
  });
  CHECK(found.restore(backup).added_cards == 0);
  CHECK(found.titles(garden) == Titles{"Beds"});
}

TEST_CASE("A backed up Home goes into the Home of the device", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  const auto diary = lost.write(lost.home, "Diary", "Monday");
  const auto garden = lost.make("Garden");
  const auto beans = lost.write(garden, "Beans");
  lost.link(garden, beans, diary, lost.home);
  const auto home_backup = lost.back_up(lost.home);
  const auto garden_backup = lost.back_up(garden);
  REQUIRE(home_backup.is_home);

  const bool home_first = GENERATE(true, false);
  CAPTURE(home_first);
  Device found(dir / "found");
  found.write(found.home, "New here");
  if (!home_first) found.restore(garden_backup);
  const auto restored = found.restore(home_backup);
  if (home_first) found.restore(garden_backup);
  CHECK(restored.project.project_id == found.home);
  CHECK(restored.added_cards == 1);
  // It has one of Holder's welcome cards already.
  CHECK(found.titles(found.home) == Titles{"Welcome to Holder", "New here", "Diary"});
  CHECK(found.read(found.home, diary).content == "Monday");
  CHECK(found.projects() == 2);
  CHECK(found.use([&] {
    return holder::home::is_home(found.stored(found.home));
  }));

  // The link from the other project finds it there.
  const auto links = found.use([&] {
    return contract::list_card_links(found.context, garden, beans, false);
  });
  REQUIRE(links.size() == 1);
  CHECK(links[0].target_id == diary);
  CHECK(links[0].target_project_id == found.home);

  found.edit(found.home, diary, "Tuesday");
  CHECK(found.restore(home_backup).added_cards == 0);
  CHECK(found.restore(found.back_up(found.home)).added_cards == 0);
  CHECK(found.cards(found.home).size() == 3);
  CHECK(found.read(found.home, diary).content == "Tuesday");
}

TEST_CASE("A project that is here is never changed by a backup", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device phone(dir / "phone");
  const auto garden = phone.make("Garden", false);
  const auto beds = phone.write(garden, "Beds");
  const auto beans = phone.write(garden, "Beans", "Runner beans");
  phone.link(garden, beans, beds);
  const auto old = phone.back_up(garden);

  SECTION("its history has the backup") {
    phone.edit(garden, beans, "French beans");
    phone.use([&] {
      contract::trash_card(phone.context, garden, beds, contract::TrashCardChildren::Promote);
      return 0;
    });
    const auto head = phone.head(garden);
    const auto result = phone.restore(old);
    CHECK(result.project.project_id == garden);
    CHECK(result.added_cards == 0);
    CHECK(result.cards_in_trash == 1);
    CHECK(phone.head(garden) == head);
    CHECK(phone.projects() == 2);
  }

  SECTION("its history doesn't") {
    auto backup = old;
    backup.commit = std::string(40, '1');
    // Everything reads the same.
    CHECK(phone.restore(backup).added_cards == 0);
    CHECK(phone.projects() == 2);

    phone.edit(garden, beans, "French beans");
    const auto head = phone.head(garden);
    const auto result = phone.restore(backup);
    CHECK(result.added_cards == 1);
    CHECK(result.project.project_id != garden);
    CHECK(phone.head(garden) == head);
    CHECK(phone.read(garden, beans).content == "French beans");
    const auto copies = phone.cards(result.project.project_id);
    REQUIRE(copies.size() == 1);
    CHECK(copies[0].card_id != beans);
    CHECK(phone.read(result.project.project_id, copies[0].card_id).content == "Runner beans");
    // Its link still leads to the card that wasn't copied.
    const auto links = phone.use([&] {
      return contract::list_card_links(
          phone.context,
          result.project.project_id,
          copies[0].card_id,
          false
      );
    });
    REQUIRE(links.size() == 1);
    CHECK(links[0].target_id == beds);
    CHECK(links[0].target_project_id == garden);

    CHECK(result.cards_in_trash == 0);
    phone.use([&] {
      contract::trash_card(
          phone.context,
          result.project.project_id,
          copies[0].card_id,
          contract::TrashCardChildren::Promote
      );
      return 0;
    });
    const auto again = phone.restore(backup);
    CHECK(again.added_cards == 0);
    CHECK(again.cards_in_trash == 1);
    CHECK(again.project.project_id == result.project.project_id);
    CHECK(phone.projects() == 3);
  }

  SECTION("nobody knows, as the backup names no commit") {
    auto backup = old;
    backup.commit = std::nullopt;
    CHECK(phone.restore(backup).added_cards == 0);
    CHECK(phone.projects() == 2);
  }
}

TEST_CASE("A restored project leaves what Home knows of the real one", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device device(dir / "device");
  const auto garden = device.make("Garden");
  device.write(garden, "Beans");
  const auto address = (dir / "garden.git").generic_string();
  git_repository* bare = nullptr;
  REQUIRE(git_repository_init(&bare, address.c_str(), 1) == 0);
  git_repository_free(bare);
  device.use([&] {
    contract::ProjectUpdate change;
    change.git_remote_url = address;
    contract::update_project(device.context, garden, change);
    return 0;
  });
  const auto backup = device.back_up(garden);
  const auto key_id = *device.stored(garden).project_key_id;
  const auto record = [&] {
    return device.use([&] {
      return *holder::home::get_home_record(device.stored(device.home), "projects", garden);
    });
  };
  const auto before = record();
  REQUIRE(before.at("git_remote_url") == address);
  device.use([&] {
    contract::delete_project(device.context, garden);
    return 0;
  });

  CHECK(device.restore(backup).project.project_id == garden);
  const auto after = record();
  CHECK(after.at("git_remote_url") == address);
  CHECK(after.at("project_key_id") == key_id);
  CHECK(after.at("key:" + key_id) == before.at("key:" + key_id));
}

TEST_CASE("An ID in a backup is only kept if it can be", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  const auto garden = lost.make("Garden", false);
  const auto beans = lost.write(garden, "Beans");
  const auto backup = lost.back_up(garden);
  Device found(dir / "found");

  SECTION("something else has it") {
    found.restore(backup);
    // The same card, in another project's backup.
    auto other = backup;
    const std::string shed = "0190a5b6-0000-7000-8000-000000000001";
    for (std::size_t at = 0; (at = other.snapshot.find(garden, at)) != std::string::npos;)
      other.snapshot.replace(at, garden.size(), shed);
    const auto result = found.restore(other);
    CHECK(result.project.project_id == shed);
    REQUIRE(found.cards(shed).size() == 1);
    const auto id = found.cards(shed)[0].card_id;
    CHECK(id != beans);
    CHECK(found.cards(garden).size() == 1);
    const auto notes = holder::project::restored_backups(found.stored(shed));
    REQUIRE(notes.size() == 1);
    CHECK(notes[0].new_ids.at(beans) == id);
    CHECK(found.restore(other).added_cards == 0);
  }

  SECTION("it would name a file somewhere else") {
    auto damaged = backup;
    for (std::size_t at = 0; (at = damaged.snapshot.find(beans, at)) != std::string::npos;)
      damaged.snapshot.replace(at, beans.size(), "../../../../outside");
    CHECK(found.restore(damaged).added_cards == 1);
    CHECK(found.cards(garden)[0].card_id.size() == beans.size());
    for (std::size_t at = 0; (at = damaged.snapshot.find(garden, at)) != std::string::npos;)
      damaged.snapshot.replace(at, garden.size(), "../garden");
    CHECK_THROWS_AS(found.restore(damaged), contract::InvalidArgument);
  }

  SECTION("there is nothing in it") {
    auto empty = backup;
    empty.snapshot = "\n";
    CHECK_THROWS_AS(found.restore(empty), contract::InvalidArgument);
  }
}

TEST_CASE("People and attachments in a backup keep their IDs too", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  const auto letter = lost.write(lost.home, "Letter");
  const auto [alice, scan, asset] = lost.use([&] {
    const auto person = contract::create_identity(lost.context, lost.home).identity_id;
    const std::string location = "0190a5b6-0000-7000-8000-00000000000a";
    const std::string resource = "0190a5b6-0000-7000-8000-00000000000b";
    const std::string file = "0190a5b6-0000-7000-8000-00000000000c";
    holder::resource::LocationStore(lost.db, nullptr, &lost.git)
        .put({location, lost.home, "Shelf", "local_directory", {}, 1, 1});
    holder::model::ResourceBundle bundle;
    bundle.resource = {resource, lost.home, "pdf", "Scan", {}, 1, 1};
    bundle.assets = {
        {file,
         resource,
         "scan.pdf",
         "application/pdf",
         3,
         std::string(64, 'a'),
         1,
         1,
         {{"0190a5b6-0000-7000-8000-00000000000d",
           file,
           location,
           "scan",
           "plain",
           3,
           std::string(64, 'a'),
           1}}}
    };
    holder::resource::ResourceStore(lost.db, nullptr, &lost.git).put(bundle);
    for (const auto& [type, id] :
         {std::pair{contract::NewLinkTargetType::Identity, person},
          std::pair{contract::NewLinkTargetType::Resource, resource}}) {
      contract::NewLink link;
      link.target_type = type;
      link.target_id = id;
      link.kind = "mentions";
      contract::add_card_link(lost.context, lost.home, letter, link);
    }
    return std::tuple{person, resource, file};
  });
  const auto backup = lost.back_up(lost.home);

  Device found(dir / "found");
  const auto check = [&] {
    std::set<std::string> targets;
    for (const auto& link : found.use([&] {
           return contract::list_card_links(found.context, found.home, letter, false);
         }))
      targets.insert(link.target_id);
    CHECK(targets == std::set<std::string>{alice, scan});
    const auto resource = found.use([&] {
      return contract::get_resource(found.context, found.home, scan);
    });
    REQUIRE(resource.assets.size() == 1);
    CHECK(resource.assets[0].asset_id == asset);
    CHECK(resource.assets[0].placements.size() == 1);
    found.use([&] {
      CHECK(contract::get_identity(found.context, found.home, alice).identity_id == alice);
      return 0;
    });
  };
  CHECK(found.restore(backup).added_cards == 1);
  check();

  // Alice gets a name here.
  const auto name = found.use([&] {
    holder::identity::IdentityStore people(found.db, &found.git);
    holder::model::Claim claim;
    claim.project_id = found.home;
    claim.subject = {"identity", alice};
    claim.property = "known_as";
    claim.value = holder::model::ClaimText{"Alice"};
    claim.recorded_at = 5;
    const auto added = people.add_claim(claim).claim_id;
    people.set_preferred_name(found.home, alice, {}, added);
    return added;
  });

  // A card that isn't even in the Trash any more comes back, and finds the rest still here.
  found.use([&] {
    contract::trash_card(found.context, found.home, letter, contract::TrashCardChildren::Promote);
    contract::empty_trash(found.context, found.home, contract::EmptyTrashType::All);
    return 0;
  });
  CHECK(found.restore(backup).added_cards == 1);
  check();
  found.use([&] {
    const auto person = contract::get_identity(found.context, found.home, alice);
    CHECK(person.preferred_name_claim_id == name);
    return 0;
  });
  CHECK(found.restore(backup).added_cards == 0);
}

TEST_CASE("Restoring into Home carries on after it was stopped", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  const auto diary = lost.write(lost.home, "Diary");
  const auto alice = lost.use([&] {
    return contract::create_identity(lost.context, lost.home).identity_id;
  });
  const auto backup = lost.back_up(lost.home);

  Device found(dir / "found");
  const auto note = fs::path(found.stored(found.home).root_path) /
                    holder::project::kRestoredBackupsPath;
  // Everything is there but the note.
  found.restore(backup);
  REQUIRE(fs::remove(note));
  const auto again = found.restore(backup);
  CHECK(again.project.project_id == found.home);
  CHECK(again.added_cards == 0);
  CHECK(found.titles(found.home) == Titles{"Welcome to Holder", "Diary"});

  // The cards are there, and the people aren't yet.
  Device other(dir / "other");
  auto cards = backup;
  cards.snapshot.clear();
  std::istringstream lines(backup.snapshot);
  for (std::string line; std::getline(lines, line);)
    if (nlohmann::json::parse(line).contains("card")) cards.snapshot += line + "\n";
  other.restore(cards);
  CHECK(other.restore(backup).added_cards == 0);
  CHECK(other.titles(other.home) == Titles{"Welcome to Holder", "Diary"});
  other.use([&] {
    CHECK(contract::get_identity(other.context, other.home, alice).identity_id == alice);
    return 0;
  });
  CHECK(other.read(other.home, diary).title == "Diary");
}

TEST_CASE("A card comes back under a parent that is here", "[restore-backup]") {
  const auto dir = holder::test::make_temp_dir();
  Device lost(dir / "lost");
  Device found(dir / "found");

  SECTION("from a later backup of a Home") {
    const auto diary = lost.write(lost.home, "Diary");
    const auto first = lost.back_up(lost.home);
    const auto shopping = lost.write(lost.home, "Shopping", "body", diary);
    const auto eggs = lost.write(lost.home, "Eggs", "body", shopping);
    const auto second = lost.back_up(lost.home);
    found.restore(first);
    CHECK(found.restore(second).added_cards == 2);
    CHECK(found.read(found.home, shopping).parent_card_id == diary);
    CHECK(found.read(found.home, eggs).parent_card_id == shopping);
  }

  SECTION("after it was deleted for good") {
    const auto garden = lost.make("Garden");
    const auto shed = lost.write(garden, "Shed");
    const auto tools = lost.write(garden, "Tools", "body", shed);
    const auto backup = lost.back_up(garden);
    found.restore(backup);
    const auto remove = [&](const std::string& card, bool for_good) {
      found.use([&] {
        contract::trash_card(found.context, garden, card, contract::TrashCardChildren::Promote);
        if (for_good) contract::empty_trash(found.context, garden, contract::EmptyTrashType::All);
      });
    };
    remove(tools, true);
    SECTION("with its parent in place") {
      CHECK(found.restore(backup).added_cards == 1);
      CHECK(found.read(garden, tools).parent_card_id == shed);
    }
    SECTION("with its parent in the Trash") {
      remove(shed, false);
      CHECK(found.restore(backup).added_cards == 1);
      CHECK_FALSE(found.read(garden, tools).parent_card_id);
    }
  }
}
