#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"

#include "card/CardRepo.h"

#include <optional>
#include <string>

namespace {

std::optional<std::string> id_of(const std::optional<holder::contract::CardSummary>& card) {
  if (!card) return std::nullopt;
  return card->card_id;
}

} // namespace

TEST_CASE(
    "Contract card neighbours follow edit order and sibling order, live cards only",
    "[contract][neighbours]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  context.projects_root = dir / "projects";

  const auto make_project = [&](const char* name) {
    holder::contract::NewProject request;
    request.name = name;
    request.privacy_mode = holder::contract::NewProjectPrivacyMode::Plain;
    return holder::contract::create_project(context, request);
  };
  const auto project = make_project("Neighbours");
  const auto other = make_project("Elsewhere");
  const auto make_card = [&](const std::string& project_id,
                             const char* title,
                             std::optional<std::string> parent = std::nullopt) {
    holder::contract::NewCard request;
    request.title = title;
    request.parent_card_id = std::move(parent);
    return holder::contract::create_card(context, project_id, request);
  };
  // Roots a, b, c in that sibling order; d under a.
  const auto a = make_card(project.project_id, "A");
  const auto b = make_card(project.project_id, "B");
  const auto c = make_card(project.project_id, "C");
  const auto d = make_card(project.project_id, "D", a.card_id);
  const auto trashed = make_card(project.project_id, "Trashed");
  const auto foreign = make_card(other.project_id, "Foreign");
  const auto edited = [&](const std::string& card_id, long long at) {
    db.exec(
        "UPDATE cards SET updated_at = " + std::to_string(at) + " WHERE card_id = '" + card_id +
        "';"
    );
  };
  edited(a.card_id, 100);
  edited(c.card_id, 200);
  edited(trashed.card_id, 250);
  edited(b.card_id, 300);
  edited(d.card_id, 400);
  edited(foreign.card_id, 150);
  holder::card::CardRepo(db).soft_delete(trashed.card_id, 260, 260);

  const auto around_b =
      holder::contract::get_card_neighbours(context, project.project_id, b.card_id);
  CHECK(id_of(around_b.newer) == d.card_id);
  CHECK(id_of(around_b.older) == c.card_id); // not the trashed card edited in between
  CHECK(id_of(around_b.next_sibling) == c.card_id);
  CHECK(id_of(around_b.previous_sibling) == a.card_id);
  REQUIRE(around_b.newer.has_value());
  CHECK(around_b.newer->title == "D");
  CHECK_FALSE(around_b.newer->deleted_at.has_value());

  const auto around_a =
      holder::contract::get_card_neighbours(context, project.project_id, a.card_id);
  CHECK(id_of(around_a.newer) == c.card_id); // not the other project's card at 150
  CHECK_FALSE(around_a.older.has_value());
  CHECK(id_of(around_a.next_sibling) == b.card_id);
  CHECK_FALSE(around_a.previous_sibling.has_value());

  const auto around_d =
      holder::contract::get_card_neighbours(context, project.project_id, d.card_id);
  CHECK_FALSE(around_d.newer.has_value());
  CHECK(id_of(around_d.older) == b.card_id);
  CHECK_FALSE(around_d.next_sibling.has_value());
  CHECK_FALSE(around_d.previous_sibling.has_value());

  SECTION("ties fall back to card ID") {
    edited(c.card_id, 300); // b and c edited in the same second
    db.exec(
        "UPDATE cards SET sort_key = 1.0 WHERE card_id IN ('" + b.card_id + "', '" + c.card_id +
        "');"
    );
    const auto& low = b.card_id < c.card_id ? b : c;
    const auto& high = b.card_id < c.card_id ? c : b;
    const auto around_low =
        holder::contract::get_card_neighbours(context, project.project_id, low.card_id);
    CHECK(id_of(around_low.newer) == high.card_id);
    CHECK(id_of(around_low.next_sibling) == high.card_id);
    const auto around_high =
        holder::contract::get_card_neighbours(context, project.project_id, high.card_id);
    CHECK(id_of(around_high.older) == low.card_id);
    CHECK(id_of(around_high.previous_sibling) == low.card_id);
  }

  SECTION("a trashed, missing or foreign card is not found") {
    REQUIRE_THROWS_AS(
        holder::contract::get_card_neighbours(context, project.project_id, trashed.card_id),
        holder::contract::NotFound
    );
    REQUIRE_THROWS_AS(
        holder::contract::get_card_neighbours(context, project.project_id, "missing"),
        holder::contract::NotFound
    );
    REQUIRE_THROWS_AS(
        holder::contract::get_card_neighbours(context, project.project_id, foreign.card_id),
        holder::contract::NotFound
    );
    REQUIRE_THROWS_AS(
        holder::contract::get_card_neighbours(context, "missing-project", a.card_id),
        holder::contract::NotFound
    );
  }
}
