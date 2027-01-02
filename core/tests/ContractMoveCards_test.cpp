// Moving a card, with the cards below it, to another project.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "privacy/SecretStore.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "resource/LocationBindingStore.h"
#include "resource/LocationRepo.h"
#include "resource/ResourceRepo.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
namespace fs = std::filesystem;

std::string read(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Host {
  fs::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  bool encrypted;
  std::string home;
  std::string shared;

  explicit Host(bool with_keys = true)
      : encrypted(with_keys) {
    fs::create_directories(dir / "keys");
    context.data_dir = dir / "data";
    context.projects_root = dir / "projects";
    home = project("Alice's own");
    shared = project("Shopping");
  }

  std::string project(const std::string& name) {
    contract::NewProject project;
    project.name = name;
    project.privacy_mode = encrypted ? contract::NewProjectPrivacyMode::EncryptedGit
                                     : contract::NewProjectPrivacyMode::Plain;
    return contract::create_project(context, project).project_id;
  }

  std::string card(
      const std::string& in,
      const std::string& title,
      const std::string& content = "",
      const std::optional<std::string>& parent = std::nullopt
  ) {
    contract::NewCard card;
    card.title = title;
    card.content = content;
    if (parent) card.parent_card_id = parent;
    return contract::create_card(context, in, card).card_id;
  }

  contract::Card get(const std::string& in, const std::string& id) {
    return contract::get_card(context, in, id);
  }

  void link(
      const std::string& in,
      const std::string& from,
      const std::string& to,
      const std::optional<std::string>& to_project = std::nullopt,
      contract::NewLinkTargetType type = contract::NewLinkTargetType::Card
  ) {
    contract::NewLink link;
    link.target_type = type;
    link.target_id = to;
    link.target_project_id = to_project;
    contract::add_card_link(context, in, from, link);
  }

  // Where a card's links lead: the project and the ID.
  std::vector<std::pair<std::string, std::string>> links(
      const std::string& in,
      const std::string& id
  ) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& link : contract::list_card_links(context, in, id, true))
      out.emplace_back(link.target_project_id, link.target_id);
    std::ranges::sort(out);
    return out;
  }

  std::string location(const std::string& in, const std::string& name = "Local") {
    contract::NewStorageLocation location;
    location.project_id = in;
    location.name = name;
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    return contract::create_storage_location(context, location).location_id;
  }

  std::string attach(
      const std::string& in,
      const std::string& card,
      const std::string& place,
      const std::string& name = "beach.jpg"
  ) {
    const auto path = dir / name;
    std::ofstream(path, std::ios::binary) << "bytes of " << name;
    return contract::import_asset_file(context, {in, card, place, path.string()}).resource_id;
  }

  contract::CardsMoved move(const std::string& id, std::optional<std::string> place = {}) {
    contract::CardMoveToProject to;
    to.project_id = shared;
    to.location_id = std::move(place);
    return contract::move_card_to_project(context, home, id, to);
  }

  std::vector<contract::Identity> people(const std::string& in) {
    return contract::list_identities(context, in, std::nullopt, 100, std::nullopt).items;
  }

  std::size_t live(const std::string& in) {
    std::size_t count = 0;
    for (const auto& card : holder::card::CardRepo(db).list_all(in))
      if (!card.deleted_at) ++count;
    return count;
  }

  fs::path root(const std::string& id) {
    return holder::project::ProjectRepo(db).get(id)->root_path;
  }

  std::optional<std::string> head(const std::string& id) {
    holder::git::GitRepo repo;
    repo.open_existing(root(id));
    return repo.head_oid();
  }

  // What a device that only has the files would show.
  void read_again(const std::string& id) {
    holder::store::Rebuilder(db, &fts).rebuild_project(*holder::project::ProjectRepo(db).get(id));
  }
};

} // namespace

TEST_CASE("A card moves to another project with everything below it", "[move-cards]") {
  Host host(GENERATE(true, false));
  const auto list = host.card(host.home, "Party", "Bring #cake");
  const auto drinks = host.card(host.home, "Drinks", "Lemonade", list);
  const auto ice = host.card(host.home, "Ice", "Two bags", drinks);
  const auto food = host.card(host.home, "Food", "Crisps", list);
  const auto other = host.card(host.home, "Diary", "Mine");
  contract::add_card_tag(host.context, host.home, list, "weekend");
  contract::NewMilestone milestone;
  milestone.kind = "deadline";
  milestone.description = "Buy it all";
  contract::add_card_milestone(host.context, host.home, list, milestone);
  const auto before = host.get(host.home, list);

  const auto moved = host.move(list);

  std::map<std::string, std::string> ids;
  for (const auto& card : moved.moved)
    ids[card.old_card_id] = card.new_card_id;
  REQUIRE(ids.size() == 4);
  CHECK(moved.moved.front().old_card_id == list);
  CHECK(moved.people_left_behind.empty());
  CHECK(moved.card.card_id == ids.at(list));
  for (const bool again : {false, true}) {
    if (again) {
      host.read_again(host.home);
      host.read_again(host.shared);
    }
    const auto card = host.get(host.shared, ids.at(list));
    CHECK(card.title == "Party");
    CHECK(card.content == "Bring #cake");
    CHECK(card.tags == std::vector<std::string>{"cake", "weekend"});
    CHECK(card.created_at == before.created_at);
    CHECK(card.updated_at == before.updated_at);
    CHECK_FALSE(card.parent_card_id);
    CHECK(host.get(host.shared, ids.at(drinks)).parent_card_id == ids.at(list));
    CHECK(host.get(host.shared, ids.at(food)).parent_card_id == ids.at(list));
    CHECK(host.get(host.shared, ids.at(ice)).parent_card_id == ids.at(drinks));
    CHECK(host.get(host.shared, ids.at(ice)).content == "Two bags");
    const auto milestones = contract::list_card_milestones(host.context, host.shared, ids.at(list));
    REQUIRE(milestones.size() == 1);
    CHECK(milestones.front().description == "Buy it all");
    CHECK(host.live(host.shared) == 4);
    CHECK(host.live(host.home) == 1);
    CHECK(host.get(host.home, other).content == "Mine");
  }
  // The originals can be brought back.
  CHECK(contract::restore_card(host.context, host.home, list).content == "Bring #cake");
}

TEST_CASE(
    "Moving a card keeps AI credit when the move rewrites a link",
    "[move-cards][ai-credit]"
) {
  Host host;
  const auto parent = host.card(host.home, "Trip");
  contract::NewCard child;
  child.title = "Packing";
  child.content = "For [[" + parent + "]]";
  child.parent_card_id = parent;
  child.written_by_ai = true;
  const auto draft = contract::create_card(host.context, host.home, child);
  REQUIRE(draft.written_by_ai);

  const auto moved = host.move(parent);
  REQUIRE(moved.moved.size() == 2);
  CHECK_FALSE(moved.card.written_by_ai);
  const auto copy = host.get(host.shared, moved.moved.at(1).new_card_id);
  CHECK(copy.content == "For [[" + moved.card.card_id + "]]");
  CHECK(copy.written_by_ai);
}

TEST_CASE("A card goes to the end of the other project's cards", "[move-cards]") {
  Host host;
  const auto milk = host.card(host.shared, "Milk");
  const auto moved = host.move(host.card(host.home, "Eggs"));
  CHECK(moved.card.sort_key > host.get(host.shared, milk).sort_key);
}

TEST_CASE("Links follow a card that moves, in both directions", "[move-cards]") {
  Host host;
  const auto stays = host.card(host.home, "Stays");
  const auto top = host.card(host.home, "Moves");
  const auto child = host.card(host.home, "Moves too", "", top);
  const auto there = host.card(host.shared, "There already");
  const auto third = host.project("Third");
  const auto elsewhere = host.card(third, "Elsewhere");
  host.link(host.home, top, stays);
  host.link(host.home, top, child);
  host.link(host.home, top, there, host.shared);
  host.link(host.home, stays, top);
  host.link(host.shared, there, child, host.home);
  host.link(third, elsewhere, top, host.home);

  const auto moved = host.move(top);
  const auto new_top = moved.moved.at(0).new_card_id;
  const auto new_child = moved.moved.at(1).new_card_id;

  for (const bool again : {false, true}) {
    if (again)
      for (const auto& id : {host.home, host.shared, third})
        host.read_again(id);
    std::vector<std::pair<std::string, std::string>> expected{
        {host.home, stays},
        {host.shared, new_child},
        {host.shared, there}
    };
    std::ranges::sort(expected);
    CHECK(host.links(host.shared, new_top) == expected);
    using Links = std::vector<std::pair<std::string, std::string>>;
    CHECK(host.links(host.home, stays) == Links{{host.shared, new_top}});
    CHECK(host.links(host.shared, there) == Links{{host.shared, new_child}});
    CHECK(host.links(third, elsewhere) == Links{{host.shared, new_top}});
  }
}

TEST_CASE("Links to people stay behind when a card moves", "[move-cards]") {
  Host host;
  const auto card = host.card(host.home, "Dinner");
  const auto guest = contract::create_identity(host.context, host.home).identity_id;
  const auto cook = contract::create_identity(host.context, host.home).identity_id;
  host.link(host.home, card, guest, std::nullopt, contract::NewLinkTargetType::Identity);
  contract::NewMilestone milestone;
  milestone.description = "Cook";
  milestone.people = std::vector<contract::MilestonePerson>{
      {cook, contract::MilestonePersonRole::Responsible}
  };
  contract::add_card_milestone(host.context, host.home, card, milestone);

  const auto moved = host.move(card);

  auto people = std::vector{guest, cook};
  std::ranges::sort(people);
  CHECK(moved.people_left_behind == people);
  CHECK(host.links(host.shared, moved.card.card_id).empty());
  const auto milestones =
      contract::list_card_milestones(host.context, host.shared, moved.card.card_id);
  REQUIRE(milestones.size() == 1);
  CHECK(milestones.front().description == "Cook");
  CHECK(milestones.front().people.empty());
  CHECK(host.people(host.shared).empty());
  CHECK(host.people(host.home).size() == 2);
}

TEST_CASE("People credited on an attached file stay behind", "[move-cards][assets]") {
  Host host;
  const auto place = host.location(host.home);
  const auto card = host.card(host.home, "Reading");
  const auto paper = host.attach(host.home, card, place, "paper.pdf");
  const auto other = host.attach(host.home, host.card(host.home, "Later"), place, "other.pdf");
  const auto person = [&] {
    return contract::create_identity(host.context, host.home).identity_id;
  };
  const auto credit = [&](const std::string& resource, const std::string& who) {
    contract::NewResourceAttribution attribution;
    attribution.identity_id = who;
    attribution.role = contract::NewResourceAttributionRole::Creator;
    return contract::add_resource_attribution(host.context, host.home, resource, attribution)
        .claim_id;
  };
  const auto author = person();
  const auto wrong = person();
  credit(paper, author);
  credit(other, person());
  contract::withdraw_claim(host.context, host.home, credit(paper, wrong));

  const auto moved = host.move(card);

  CHECK(moved.people_left_behind == std::vector{author});
  CHECK(host.people(host.shared).empty());
  CHECK(host.people(host.home).size() == 3);
}

TEST_CASE("Attached files move with their card", "[move-cards][assets]") {
  Host host;
  const auto place = host.location(host.home);
  const auto card = host.card(host.home, "Holiday");
  const auto resource = host.attach(host.home, card, place);
  contract::CardUpdate update;
  update.content = "![beach](holder://resource/" + resource + ")";
  update.overwrite = true;
  contract::update_card(host.context, host.home, card, update);
  std::optional<std::string> chosen;
  SECTION("to a project that has no place for files yet") {}
  SECTION("to its one place") { host.location(host.shared); }
  SECTION("to the place that was asked for") {
    host.location(host.shared, "One");
    chosen = host.location(host.shared, "Two");
  }

  const auto moved = host.move(card, chosen);

  const auto resources =
      contract::list_card_resources(host.context, host.shared, moved.card.card_id);
  REQUIRE(resources.size() == 1);
  const auto& copy = resources.front();
  CHECK(copy.resource_id != resource);
  CHECK(moved.card.content == "![beach](holder://resource/" + copy.resource_id + ")");
  const auto file =
      holder::resource::ResourceRepo(host.db).get_bundle(copy.resource_id)->assets.at(0);
  if (chosen) CHECK(file.placements.at(0).location_id == *chosen);
  const auto out = (host.dir / "out.jpg").string();
  contract::retrieve_asset_file(host.context, copy.resource_id, file.asset_id, std::nullopt, out);
  CHECK(read(out) == "bytes of beach.jpg");
  // The original still has its own, in case it is restored.
  CHECK(holder::resource::ResourceRepo(host.db).get_bundle(resource));
  CHECK(fs::is_empty(host.context.data_dir / "server" / "asset-staging"));
}

TEST_CASE("Files go to the place this device prefers", "[move-cards][assets]") {
  Host host;
  const auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(
      host.dir / "secrets"
  );
  host.context.secret_store = secrets.get();
  const auto card = host.card(host.home, "Beach");
  const auto from = host.location(host.home);
  const auto one = host.location(host.shared, "One");
  const auto two = host.location(host.shared, "Two");
  holder::resource::LocationBindingStore bindings(*secrets);
  for (const auto& [project, place] :
       {std::pair{host.home, from}, {host.shared, one}, {host.shared, two}})
    bindings.bind(
        project,
        place,
        {1, "local_directory", {{"root_path", (host.dir / place).string()}}},
        "",
        1
    );
  host.attach(host.home, card, from);
  CHECK_THROWS_WITH(host.move(card), Catch::Matchers::ContainsSubstring("say which one to use"));
  bindings.set_preferred(host.shared, two, 1);
  host.move(card);
  const auto copies = holder::resource::ResourceRepo(host.db).list(host.shared);
  REQUIRE(copies.size() == 1);
  const auto stored =
      holder::resource::ResourceRepo(host.db).get_bundle(copies.front().resource_id)->assets.at(0);
  CHECK(stored.placements.at(0).location_id == two);
  host.context.secret_store = nullptr;
}

TEST_CASE("A file from the cloud never ends up on this device only", "[move-cards][assets]") {
  Host host;
  const auto card = host.card(host.home, "Beach");
  std::vector<std::pair<std::string, std::string>> files; // The resource and its place.
  for (const auto* name : {"one.jpg", "two.jpg"}) {
    const auto place = host.location(host.home, name);
    files.emplace_back(host.attach(host.home, card, place, name), place);
  }
  // They are copied in the order of their IDs, and either may be the one from the cloud.
  std::ranges::sort(files);
  const auto from_cloud = GENERATE(std::size_t{0}, std::size_t{1});
  host.db.exec(
      "UPDATE storage_locations SET provider = 'google-drive' WHERE location_id = '" +
      files[from_cloud].second + "';"
  );
  std::string why = "nowhere to keep attached files";
  std::size_t places = 0;
  SECTION("when the other project has no place") {}
  SECTION("when its only place is on this device") {
    host.location(host.shared);
    why = "only on this device";
    places = 1;
  }
  CHECK_THROWS_WITH(host.move(card), Catch::Matchers::ContainsSubstring(why));
  CHECK(host.live(host.home) == 1);
  CHECK(host.live(host.shared) == 0);
  CHECK(holder::resource::LocationRepo(host.db).list(host.shared).size() == places);
}

TEST_CASE(
    "The same file only on this device doesn't stand in for one from the cloud",
    "[move-cards][assets]"
) {
  Host host;
  const auto here = host.location(host.home);
  const auto card = host.card(host.home, "Beach");
  host.attach(host.home, card, here);
  const auto there = host.location(host.shared);
  const auto same = host.attach(host.shared, host.card(host.shared, "Same"), there);
  const auto in_cloud = [&](const std::string& place) {
    host.db.exec(
        "UPDATE storage_locations SET provider = 'google-drive' WHERE location_id = '" + place +
        "';"
    );
  };
  bool moves = true;
  SECTION("when both are only on this device") {}
  SECTION("when both are in the cloud") {
    in_cloud(here);
    in_cloud(there);
  }
  SECTION("when only the other project's is in the cloud") { in_cloud(there); }
  SECTION("when only the card's is in the cloud") {
    in_cloud(here);
    moves = false;
  }
  if (moves) {
    const auto moved = host.move(card);
    CHECK(
        host.links(host.shared, moved.card.card_id) ==
        std::vector<std::pair<std::string, std::string>>{{host.shared, same}}
    );
  } else {
    CHECK_THROWS_WITH(host.move(card), Catch::Matchers::ContainsSubstring("only on this device"));
    CHECK(host.live(host.home) == 1);
    CHECK(host.live(host.shared) == 1);
  }
}

TEST_CASE("Nothing moves when it can't all move", "[move-cards]") {
  Host host;
  const auto card = host.card(host.home, "Holiday");
  const auto place = host.location(host.home);
  host.attach(host.home, card, place);
  const auto home_head = host.head(host.home);
  auto shared_head = host.head(host.shared);
  const auto unchanged = [&] {
    CHECK(host.live(host.home) == 1);
    CHECK(host.live(host.shared) == 0);
    CHECK(host.head(host.home) == home_head);
    CHECK(host.head(host.shared) == shared_head);
    CHECK(holder::resource::ResourceRepo(host.db).list(host.shared).empty());
  };
  SECTION("an attached file is gone") {
    fs::remove_all(host.context.data_dir / "resource-store");
    try {
      host.move(card);
      FAIL("moved without its file");
    } catch (const contract::Conflict& error) {
      CHECK(std::string(error.what()).find("beach.jpg") != std::string::npos);
    }
    unchanged();
  }
  SECTION("it isn't clear where the file should go") {
    host.location(host.shared, "One");
    host.location(host.shared, "Two");
    shared_head = host.head(host.shared);
    CHECK_THROWS_AS(host.move(card), contract::Conflict);
    unchanged();
  }
  SECTION("the place is another project's") {
    CHECK_THROWS_AS(host.move(card, place), contract::NotFound);
    unchanged();
  }
  SECTION("it is a script") {
    contract::NewCard draft;
    draft.title = "Water the plants";
    draft.card_type = contract::NewCardCardType::Script;
    const auto script = contract::create_card(host.context, host.home, draft).card_id;
    CHECK_THROWS_WITH(host.move(script), Catch::Matchers::ContainsSubstring("a script can't move"));
    CHECK(host.live(host.shared) == 0);
  }
  SECTION("it is there already") {
    CHECK_THROWS_AS(
        contract::move_card_to_project(host.context, host.home, card, {host.home, std::nullopt}),
        contract::InvalidMove
    );
    unchanged();
  }
  SECTION("there is no such project or card") {
    CHECK_THROWS_AS(
        contract::move_card_to_project(host.context, host.home, card, {"none", std::nullopt}),
        contract::NotFound
    );
    CHECK_THROWS_AS(host.move("none"), contract::NotFound);
    unchanged();
  }
}

TEST_CASE("A move that can't finish takes its copies back", "[move-cards]") {
  Host host;
  const auto card = host.card(host.home, "Eggs", "Six");
  const auto lock = host.root(host.home) / ".git" / "index.lock";
  std::ofstream(lock) << "";
  CHECK_THROWS(host.move(card));
  CHECK(host.live(host.home) == 1);
  CHECK(host.live(host.shared) == 0);
  fs::remove(lock);
  CHECK(host.move(card).card.content == "Six");
  CHECK(host.live(host.shared) == 1);
}

TEST_CASE(
    "Links in the text follow cards that move together, and the others are counted",
    "[move-cards]"
) {
  Host host;
  const auto stays = host.card(host.home, "Shopping list");
  const auto trip = host.card(host.home, "Trip");
  const auto packing = host.card(host.home, "Packing", "For [[Trip]]", trip);
  const auto text = "[[" + packing + "]], [[ " + packing.substr(0, 13) +
                    " ]] and [[packing]]; [[shopping list]], [[" + stays +
                    "]], [[Nothing]] and [[]] [[a\n]]";
  contract::CardUpdate update;
  update.content = text;
  update.base_revision = host.get(host.home, trip).revision;
  contract::update_card(host.context, host.home, trip, update);
  host.card(host.home, "Diary", "[[Trip]], [[trip]], [[" + packing + "]] and [[Shopping list]]");
  host.card(host.shared, "Else", "[[Trip]]");
  // One with the same title is another card.
  host.card(host.shared, "Shopping list");

  const auto moved = host.move(trip);

  const auto now = moved.moved.at(1).new_card_id;
  CHECK(
      moved.card.content == "[[" + now + "]], [[" + now +
                                "]] and [[packing]]; [[shopping list]], [[" + stays +
                                "]], [[Nothing]] and [[]] [[a\n]]"
  );
  CHECK(host.get(host.shared, now).content == "For [[Trip]]");
  CHECK(moved.text_links_left_behind == 5);
  CHECK(host.move(host.card(host.home, "Alone")).text_links_left_behind == 0);
}

TEST_CASE("Links by a title that the other project has already are counted", "[move-cards]") {
  Host host;
  const auto trip = host.card(host.home, "Trip");
  const auto packing = host.card(host.home, "Packing", "[[Trip]] and [[trip]]", trip);
  int lost = 0;
  SECTION("when it doesn't") {}
  SECTION("when it's the same") {
    host.card(host.shared, "Trip");
    lost = 2;
  }
  SECTION("when it differs in case, and one link has the exact title") {
    host.card(host.shared, "TRIP");
    lost = 1;
  }
  const auto moved = host.move(trip);
  CHECK(moved.text_links_left_behind == lost);
  CHECK(host.get(host.shared, moved.moved.at(1).new_card_id).content == "[[Trip]] and [[trip]]");
}

TEST_CASE("A move to a project that can't be written to leaves nothing there", "[move-cards]") {
  Host host;
  const auto card = host.card(host.home, "Eggs", "Six");
  const bool with_file = GENERATE(false, true);
  CAPTURE(with_file);
  if (with_file) {
    host.attach(host.home, card, host.location(host.home));
    host.location(host.shared);
  }
  const auto before = host.head(host.shared);
  const auto lock = host.root(host.shared) / ".git" / "index.lock";
  std::ofstream(lock) << "";
  CHECK_THROWS(host.move(card));
  CHECK(host.live(host.home) == 1);
  CHECK(host.live(host.shared) == 0);
  CHECK(holder::resource::ResourceRepo(host.db).list(host.shared).empty());
  fs::remove(lock);
  CHECK(host.head(host.shared) == before);
  host.move(card);
  CHECK(host.live(host.shared) == 1);
}

TEST_CASE("What a newer Holder keeps with a card moves too", "[move-cards]") {
  Host host(false);
  const auto card = host.card(host.home, "Eggs", "Six");
  const auto path = host.root(host.home) / holder::core::card_rel_path(card);
  auto text = read(path);
  text.insert(text.find('\n') + 1, "colour: yellow\n");
  std::ofstream(path, std::ios::binary) << text;
  const auto moved = host.move(card);
  CHECK(
      read(host.root(host.shared) / holder::core::card_rel_path(moved.card.card_id))
          .find("colour: yellow\n") != std::string::npos
  );
}
