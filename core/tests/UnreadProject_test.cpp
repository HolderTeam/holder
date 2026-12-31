// A database that has to be rebuilt while a project's key is missing (#1148).
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "api/RecoverySnapshots.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Migrations.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace contract = holder::contract;

struct Profile {
  Profile() { fs::create_directories(root / "keys"); }

  void open() {
    std::ifstream in(SCHEMA_SQL_PATH);
    const std::string schema{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    context.reset(contract::context_open(data.string(), schema));
  }

  void close() { context.reset(); }

  void lose_database() {
    close();
    for (const auto* suffix : {"", "-wal", "-shm"})
      fs::remove(database().string() + suffix);
  }

  fs::path database() const { return data / "server/holder.db"; }

  contract::Project make(const std::string& name) {
    contract::NewProject request;
    request.name = name;
    return contract::create_project(*context, request);
  }

  std::string write_card(const std::string& project_id, const std::string& title) {
    contract::NewCard request;
    request.title = title;
    request.content = title + " text";
    return contract::create_card(*context, project_id, request).card_id;
  }

  std::vector<contract::CardListItem> cards(const std::string& project_id) {
    return contract::list_cards(
               *context,
               project_id,
               std::nullopt,
               std::nullopt,
               contract::ListCardsOrder::CardIdAsc,
               200,
               std::nullopt,
               false,
               false,
               std::nullopt
    )
        .items;
  }

  holder::model::Project row(const std::string& id) {
    return holder::project::ProjectRepo(context->db).get(id).value();
  }

  fs::path key(const std::string& id) { return root / "keys" / (*row(id).project_key_id + ".key"); }

  // Moves a key out of the way, as if the keyring had lost it.
  void take_key(const std::string& id) {
    taken = key(id);
    fs::rename(taken, root / "taken.key");
  }
  void give_key_back() { fs::rename(root / "taken.key", taken); }

  fs::path root = holder::test::make_temp_dir();
  fs::path data = root / "data";
  fs::path taken;
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string()};
  struct Close {
    void operator()(holder_context* open) const { contract::context_destroy(open); }
  };
  std::unique_ptr<holder_context, Close> context;
};

} // namespace

TEST_CASE("A missing key keeps only its own project closed in a rebuild", "[unread]") {
  Profile profile;
  profile.open();
  const auto home = contract::ensure_home_project(*profile.context).project.value();
  const auto recipes = profile.make("Family Recipes (ours)");
  const auto other = profile.make("Garden");
  const auto recipe = profile.write_card(recipes.project_id, "Soup");
  profile.write_card(other.project_id, "Beans");
  const auto id = GENERATE(true, false) ? home.project_id : recipes.project_id;
  const auto before = profile.row(id);
  const auto count = profile.cards(id).size();
  profile.take_key(id);
  profile.lose_database();
  if (GENERATE(false, true)) std::ofstream(profile.database()) << "damaged";

  profile.open();
  const auto listed = holder::project::ProjectRepo(profile.context->db).list();
  CHECK(listed.size() == 3);
  CHECK(profile.cards(other.project_id).size() == 1);
  CHECK(profile.row(id).project_key_id == before.project_key_id);
  // It says why, instead of looking empty.
  CHECK_THROWS_AS(profile.cards(id), contract::KeyMissing);
  CHECK_THROWS_AS(contract::get_card(*profile.context, id, recipe), contract::KeyMissing);
  auto& context = *profile.context;
  CHECK_THROWS_AS(contract::list_project_tags(context, id), contract::KeyMissing);
  CHECK_THROWS_AS(contract::list_resources(context, id), contract::KeyMissing);
  CHECK_THROWS_AS(contract::list_storage_locations(context, id), contract::KeyMissing);
  CHECK_THROWS_AS(contract::list_trash(context, id, std::nullopt), contract::KeyMissing);
  CHECK_THROWS_AS(
      contract::get_calendar(context, id, "2026-12-01", "2026-12-31", "UTC", false),
      contract::KeyMissing
  );
  CHECK_THROWS_AS(
      contract::read_recovery_snapshot(context, id, std::nullopt, 500),
      contract::KeyMissing
  );
  CHECK_THROWS(contract::capture_recovery_snapshot(context, id, 1 << 20));
  CHECK(contract::list_trash(context, "nowhere", std::nullopt).empty());
  // A database rebuilt again, and an ordinary start, are no different.
  profile.lose_database();
  profile.open();
  profile.close();
  profile.open();
  CHECK_THROWS_AS(profile.cards(id), contract::KeyMissing);

  SECTION("its key comes back while Holder is running") { profile.give_key_back(); }
  SECTION("its key comes back before Holder starts") {
    profile.close();
    profile.give_key_back();
    profile.open();
    CHECK_FALSE(holder::project::is_unread(before.root_path));
  }
  CHECK(profile.cards(id).size() == count);
  const auto after = profile.row(id);
  CHECK(after.name == before.name);
  CHECK(after.created_at == before.created_at);
  CHECK(after.id_scheme == before.id_scheme);
  CHECK_FALSE(holder::project::is_unread(before.root_path));
  CHECK(holder::project::read_project_manifest(before.root_path).name == before.name);
  CHECK(holder::home::is_home(profile.row(home.project_id)));
}

TEST_CASE("A project's recovery file makes it readable after a rebuild", "[unread]") {
  Profile profile;
  profile.open();
  const auto project = profile.make("Family Recipes (ours)");
  profile.write_card(project.project_id, "Soup");
  contract::RecoveryTokenExportRequest wanted;
  wanted.pin = "quiet river lamp";
  const auto file =
      contract::export_project_recovery_token(*profile.context, project.project_id, wanted);
  profile.take_key(project.project_id);
  profile.lose_database();
  profile.open();
  CHECK(profile.row(project.project_id).name != project.name);

  contract::RecoveryTokenImportRequest request;
  request.pin = "quiet river lamp";
  request.recovery_token = file.recovery_token;
  SECTION("given for the project") {
    contract::import_project_recovery_token(*profile.context, project.project_id, request);
  }
  SECTION("given for any project") {
    contract::import_recovery_token_global(*profile.context, request);
  }
  CHECK(profile.row(project.project_id).name == project.name);
  CHECK(profile.cards(project.project_id).size() == 1);
  CHECK(
      holder::project::read_project_manifest(profile.row(project.project_id).root_path).name ==
      project.name
  );
}

TEST_CASE("Home gives an unread project its key, and never its makeshift name", "[unread]") {
  Profile profile;
  profile.open();
  const auto home = contract::ensure_home_project(*profile.context).project.value();
  const auto project = profile.make("Family Recipes (ours)");
  profile.write_card(project.project_id, "Soup");
  holder::git::RealGitOps git;
  const auto settle = [&] {
    holder::home::settle_project_list(profile.context->db, git, 100);
  };
  const auto listed_name = [&] {
    return holder::home::get_home_record(
               profile.row(home.project_id),
               holder::home::kProjectRecords,
               project.project_id
    )
        .value()
        .at("name");
  };
  settle();
  REQUIRE(listed_name() == project.name);
  profile.take_key(project.project_id);

  SECTION("which it has") {
    profile.lose_database();
    profile.open();
    settle();
    CHECK(profile.row(project.project_id).name == project.name);
    CHECK(profile.cards(project.project_id).size() == 1);
  }
  SECTION("but not while it can't") {
    auto record = holder::home::get_home_record(
                      profile.row(home.project_id),
                      holder::home::kProjectRecords,
                      project.project_id
    )
                      .value();
    record.erase("key:" + *profile.row(project.project_id).project_key_id);
    holder::home::put_home_record(
        git,
        profile.row(home.project_id),
        holder::home::kProjectRecords,
        project.project_id,
        record
    );
    profile.lose_database();
    profile.open();
    settle();
    CHECK(profile.row(project.project_id).name != project.name);
  }
  CHECK(listed_name() == project.name);
}

TEST_CASE("Any list or backup of an unread project reads it once its key is back", "[unread]") {
  Profile profile;
  profile.open();
  const auto id = profile.make("Garden").project_id;
  const auto card = profile.write_card(id, "Beans");
  contract::add_card_tag(*profile.context, id, card, "leaf");
  contract::trash_card(
      *profile.context,
      id,
      profile.write_card(id, "Weeds"),
      contract::TrashCardChildren::Promote
  );
  profile.take_key(id);
  profile.lose_database();
  profile.open();
  profile.give_key_back();
  SECTION("a backup") {
    const auto backup = contract::capture_recovery_snapshot(*profile.context, id, 1 << 20);
    CHECK(backup.find("Beans") != std::string::npos);
  }
  SECTION("a backup read in pages") {
    const auto page = contract::read_recovery_snapshot(*profile.context, id, std::nullopt, 500);
    CHECK(page.cards.size() == 1);
  }
  SECTION("its tags") { CHECK(contract::list_project_tags(*profile.context, id).size() == 1); }
  SECTION("emptying its Trash") {
    contract::empty_trash(*profile.context, id, contract::EmptyTrashType::Card);
    CHECK(contract::list_trash(*profile.context, id, std::nullopt).empty());
    CHECK(profile.cards(id).size() == 1);
  }
  SECTION("its Trash") {
    CHECK(contract::list_trash(*profile.context, id, std::nullopt).size() == 1);
  }
}

TEST_CASE("An unread project can't be renamed or written over", "[unread]") {
  Profile profile;
  profile.open();
  const auto project = profile.make("Family Recipes (ours)");
  profile.take_key(project.project_id);
  profile.lose_database();
  profile.open();
  contract::ProjectUpdate change;
  change.name = "Recipes";
  CHECK_THROWS_AS(
      contract::update_project(*profile.context, project.project_id, change),
      contract::KeyMissing
  );
  const auto unread = profile.row(project.project_id);
  profile.give_key_back();
  holder::git::RealGitOps git;
  CHECK_THROWS(holder::project::write_project_manifest(git, unread));
  CHECK(holder::project::read_project_manifest(unread.root_path).name == project.name);
  CHECK(contract::update_project(*profile.context, project.project_id, change).name == "Recipes");
  CHECK(
      holder::project::read_project_manifest(unread.root_path).created_at ==
      profile.row(project.project_id).created_at
  );
  CHECK(profile.row(project.project_id).created_at > 0);
}

TEST_CASE("A missing key and a database that can still be read", "[unread]") {
  Profile profile;
  profile.open();
  const auto project = profile.make("Family Recipes (ours)");
  const auto other = profile.make("Garden");
  profile.write_card(project.project_id, "Soup");
  profile.write_card(other.project_id, "Beans");
  profile.take_key(project.project_id);
  profile.close();

  SECTION("a current one is kept, as it knows more than the files can say") {
    std::ifstream in(SCHEMA_SQL_PATH);
    const std::string schema{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CHECK_THROWS(contract::database_rebuild(profile.data.string(), schema, false));
    profile.open();
    CHECK_FALSE(holder::project::is_unread(profile.row(project.project_id).root_path));
    CHECK(profile.cards(project.project_id).size() == 1);
  }
  SECTION("an older one is replaced, and gives the name") {
    {
      holder::platform::Db db;
      db.open(profile.database());
      db.exec(
          "UPDATE schema_version SET version = " +
          std::to_string(holder::platform::Migrations::latest_schema_version - 1) + ";"
      );
    }
    profile.open();
    CHECK(profile.row(project.project_id).name == project.name);
    CHECK(profile.row(project.project_id).created_at > 0);
    CHECK_THROWS_AS(profile.cards(project.project_id), contract::KeyMissing);
    CHECK(profile.cards(other.project_id).size() == 1);
    profile.give_key_back();
    CHECK(profile.cards(project.project_id).size() == 1);
  }
}
