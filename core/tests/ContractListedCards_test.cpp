#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
using Titles = std::vector<std::string>;

template <typename Cards> Titles titles(const Cards& cards) {
  Titles out;
  for (const auto& card : cards)
    out.push_back(card.title);
  std::ranges::sort(out);
  return out;
}

std::optional<std::string> title_of(const std::optional<contract::CardSummary>& card) {
  if (!card) return std::nullopt;
  return card->title;
}

} // namespace

TEST_CASE("The main views show only the types that are Listed", "[contract][listed-cards]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  context.projects_root = dir / "projects";
  contract::NewProject request;
  request.name = "Baking";
  request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
  const auto project = contract::create_project(context, request).project_id;

  // Nothing makes typed cards yet, so give each its type in the database.
  const auto make = [&](const char* title,
                        const char* type = nullptr,
                        std::optional<std::string> parent = std::nullopt) {
    contract::NewCard card;
    card.title = title;
    card.content = "sourdough";
    // Types are given afterwards, so a parent may already have one that refuses a plain card.
    const auto id = contract::create_card(context, project, card).card_id;
    if (type)
      db.exec(
          "UPDATE cards SET card_type = '" + std::string(type) + "' WHERE card_id = '" + id + "';"
      );
    if (parent)
      db.exec("UPDATE cards SET parent_card_id = '" + *parent + "' WHERE card_id = '" + id + "';");
    return id;
  };
  const auto bread = make("Bread");
  make("Crust", nullptr, bread);
  make("Asked about bread", "ai", bread);
  const auto thread = make("Conversation", "thread");
  const auto first = make("First reply", "ai", thread);
  const auto second = make("Second reply", "ai", thread);
  make("From the future", "hologram");
  const auto salt = make("Salt");

  using Type = contract::ListCardsCardType;
  const auto list = [&](std::optional<Type> type,
                        std::optional<contract::ListCardsParent> parent = std::nullopt,
                        std::optional<std::string> tag = std::nullopt,
                        std::int32_t limit = 200,
                        std::optional<std::string> cursor = std::nullopt) {
    return contract::list_cards(
        context,
        project,
        std::move(parent),
        std::move(tag),
        contract::ListCardsOrder::UpdatedDesc,
        limit,
        std::move(cursor),
        false,
        true,
        type
    );
  };

  SECTION("lists") {
    CHECK(titles(list(std::nullopt).items) == Titles{"Bread", "Crust", "Salt"});
    CHECK(list(Type::Any).items.size() == 8);
    CHECK(
        titles(list(Type::Ai).items) == Titles{"Asked about bread", "First reply", "Second reply"}
    );
    CHECK(titles(list(Type::Thread).items) == Titles{"Conversation"});
    CHECK(titles(list(std::nullopt, bread).items) == Titles{"Crust"});
    CHECK(list(std::nullopt, thread).items.empty());
    CHECK(titles(list(Type::Ai, thread).items) == Titles{"First reply", "Second reply"});
  }

  SECTION("child counts") {
    const auto count = [&](std::optional<Type> type, const std::string& id) {
      for (const auto& card : list(type).items)
        if (card.card_id == id) return card.child_count;
      return std::optional<std::int32_t>{};
    };
    CHECK(count(std::nullopt, bread) == 1);
    CHECK(count(Type::Any, bread) == 2);
    CHECK(count(Type::Thread, thread) == 2);
  }

  SECTION("pages") {
    const auto page = list(std::nullopt, std::nullopt, std::nullopt, 2);
    REQUIRE(page.items.size() == 2);
    REQUIRE(page.next_cursor);
    const auto rest = list(std::nullopt, std::nullopt, std::nullopt, 2, page.next_cursor);
    CHECK(rest.items.size() == 1);
    CHECK_FALSE(rest.next_cursor);
    CHECK_THROWS_AS(
        list(Type::Any, std::nullopt, std::nullopt, 2, page.next_cursor),
        contract::InvalidArgument
    );
  }

  SECTION("a tag someone gave an AI card shows it, and agrees with the tag's count") {
    contract::add_card_tag(context, project, first, "keep");
    contract::add_card_tag(context, project, bread, "keep");
    CHECK(titles(list(std::nullopt, std::nullopt, "keep").items) == Titles{"Bread", "First reply"});
    const auto tags = contract::list_project_tags(context, project);
    REQUIRE(tags.size() == 1);
    CHECK(tags.front().card_count == 2);
  }

  SECTION("project counts") {
    const auto activity = contract::list_project_activity(context);
    REQUIRE(activity.size() == 1);
    CHECK(activity.front().card_count == 3);
  }

  SECTION("the calendar") {
    db.exec("UPDATE cards SET created_at = 1767225600 + 3600, updated_at = 1767225600 + 7200;");
    const auto calendar =
        contract::get_calendar(context, project, "2026-01-01", "2026-01-01", "UTC", true);
    CHECK(titles(calendar.created_cards) == Titles{"Bread", "Crust", "Salt"});
    CHECK(titles(calendar.updated_cards) == Titles{"Bread", "Crust", "Salt"});
  }

  SECTION("neighbours are of the same kind") {
    const auto around_bread = contract::get_card_neighbours(context, project, bread);
    CHECK(title_of(around_bread.next_sibling) == "Salt");
    CHECK_FALSE(around_bread.previous_sibling);
    const auto around_salt = contract::get_card_neighbours(context, project, salt);
    CHECK(title_of(around_salt.previous_sibling) == "Bread");
    const auto around_first = contract::get_card_neighbours(context, project, first);
    CHECK(title_of(around_first.next_sibling) == "Second reply");
    CHECK_FALSE(around_first.previous_sibling);
    CHECK_FALSE(contract::get_card_neighbours(context, project, second).next_sibling);
  }

  SECTION("search finds every type, and says which") {
    const auto found = contract::search_cards(context, project, "sourdough", 20, 0);
    CHECK(found.size() == 8);
    for (const auto& card : found) {
      if (card.title == "Bread") CHECK_FALSE(card.card_type);
      if (card.title == "First reply") CHECK(card.card_type == "ai");
      if (card.title == "From the future") CHECK(card.card_type == "hologram");
    }
  }
}

TEST_CASE("A plain card can't be put in a conversation", "[contract][listed-cards]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  context.projects_root = dir / "projects";
  contract::NewProject request;
  request.name = "Baking";
  request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
  const auto project = contract::create_project(context, request).project_id;
  contract::NewCard card;
  card.title = "Conversation";
  const auto thread = contract::create_card(context, project, card).card_id;
  card.title = "Bread";
  const auto bread = contract::create_card(context, project, card).card_id;
  db.exec("UPDATE cards SET card_type = 'thread' WHERE card_id = '" + thread + "';");

  card.parent_card_id = thread;
  CHECK_THROWS_AS(contract::create_card(context, project, card), contract::InvalidArgument);
  contract::CardUpdate update;
  update.parent_card_id.emplace(thread);
  CHECK_THROWS_AS(contract::update_card(context, project, bread, update), contract::InvalidMove);
  contract::CardMove move;
  move.intent = contract::CardMoveIntent::Into;
  move.target_card_id = thread;
  CHECK_THROWS_AS(contract::move_card(context, project, bread, move), contract::InvalidMove);
  CHECK_FALSE(contract::get_card(context, project, bread).parent_card_id);
}

TEST_CASE("A script is made as one, and kept out of the main views", "[contract][listed-cards]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  context.projects_root = dir / "projects";
  contract::NewProject request;
  request.name = "Garden";
  request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
  const auto project = contract::create_project(context, request).project_id;

  const auto shown = [&](std::optional<contract::ListCardsCardType> type) {
    return titles(contract::list_cards(
                      context,
                      project,
                      std::nullopt,
                      std::nullopt,
                      contract::ListCardsOrder::CardIdAsc,
                      200,
                      std::nullopt,
                      false,
                      false,
                      type
    )
                      .items);
  };

  contract::NewCard plain;
  plain.title = "An example";
  plain.content = "```python\nprint(1)\n```";
  REQUIRE_FALSE(contract::create_card(context, project, plain).card_type);

  contract::NewCard draft;
  draft.title = "New Papers";
  draft.content = "Finds papers. #papers\n\n```python\nprint(1)\n```";
  draft.card_type = contract::NewCardCardType::Script;
  const auto script = contract::create_card(context, project, draft);
  REQUIRE(script.card_type == "script");

  REQUIRE(shown(std::nullopt) == Titles{"An example"});
  REQUIRE(shown(contract::ListCardsCardType::Script) == Titles{"New Papers"});

  // Its file says so too, which is how another device knows. Editing it doesn't change that.
  contract::CardUpdate change;
  change.content = "print(2)";
  change.base_revision = script.revision;
  const auto edited = contract::update_card(context, project, script.card_id, change);
  REQUIRE(edited.card_type == "script");
  std::ifstream file(
      std::filesystem::path(contract::get_project(context, project).root_path) / edited.rel_path
  );
  const std::string text{std::istreambuf_iterator<char>(file), {}};
  REQUIRE(text.find("card_type: script") != std::string::npos);

  // A plain card under it would be shown nowhere.
  plain.parent_card_id = script.card_id;
  REQUIRE_THROWS_AS(contract::create_card(context, project, plain), contract::InvalidArgument);
}
