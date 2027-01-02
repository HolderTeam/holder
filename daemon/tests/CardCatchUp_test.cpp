#include "api/AiRuns.h"
#include "api/ProjectLookups.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "http_test_helpers.h"
#include "platform/DeviceConfigStore.h"

#include <algorithm>

TEST_CASE("An assistant catches up from a single live card", "[project-lookups][catch-up]") {
  using namespace holder;
  using namespace holder::api;
  using Json = nlohmann::json;
  using Outcome = contract::MilestoneResolutionOutcome;

  const auto root = test::make_temp_dir();
  test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string());
  auto db = test::open_db_with_schema(root / "holder.db");
  core::initialize_device_config(db, root / "device.json");
  test::create_project(db, "here", (root / "here").string());
  test::create_project(db, "away", (root / "away").string());
  index::FtsIndexer fts(db);
  holder_context context(db, fts);
  auto note = [&](const std::string& title, std::optional<std::string> parent = {}) {
    return contract::create_card(
               context,
               "here",
               {.title = title, .content = "Private body", .parent_card_id = parent}
    )
        .card_id;
  };
  const auto house = note("House");
  const auto source = note("Renovation", house);
  auto tools = [&](LookupDestination destination = LookupDestination::Cloud) {
    return project_lookups(destination, db, &fts, "here", [](std::string) {
    });
  };
  const auto cloud = tools();
  auto ask = [&](const std::string& id) {
    return Json::parse(cloud.call("catch_up_card", {{"card_id", id}}).output);
  };
  const auto job = contract::add_card_milestone(
      context,
      "here",
      source,
      {.kind = "task", .description = "Call for a second quote"}
  );

  SECTION("A booking, a recorded service and an undated task keep distinct evidence") {
    contract::add_card_milestone(
        context,
        "here",
        source,
        {.dates = {{"start", "2001-01-01", {}}, {"Private date", "2000-01-01", {}}},
         .kind = "booking",
         .description = "Survey"}
    );
    contract::add_card_milestone(
        context,
        "here",
        source,
        {.dates = {{"occurred", {}, "2002-02-02T12:00:00Z"}, {"due", "2003-02-02", {}}},
         .kind = "service",
         .description = "Boiler",
         .resolution = contract::MilestoneResolution{Outcome::Completed}}
    );
    contract::NewResource quote{.type = "document", .label = "Garage quote.pdf"};
    quote.metadata = {{"text", {"Private extraction"}}, {"url", {"Private URL"}}};
    const auto attachment = contract::create_resource(context, "here", quote);
    contract::attach_card_resource(context, "here", source, attachment.resource_id);
    note("Private unrelated activity");

    git::GitRepo git;
    git.open_or_init(root / "here");
    const auto head = git.head_oid();
    const auto result = ask("Renovation");
    CHECK(result.at("card_id") == source);
    CHECK(result.at("title") == "Renovation");
    CHECK(result.at("unavailable").empty());
    const auto& tasks = result.at("milestones");
    REQUIRE(tasks.size() == 3);
    for (const auto& task : tasks) {
      const auto& dates = task.at("dates");
      if (task.at("kind") == "booking") {
        CHECK(task.at("outcome") == "outstanding");
        CHECK(task.at("truncated") == true);
        CHECK(dates == Json::array({{{"role", "start"}, {"date", "2001-01-01"}}}));
      } else if (task.at("kind") == "service") {
        CHECK(task.at("outcome") == "completed");
        REQUIRE(dates.size() == 2);
        CHECK(dates.front().at("datetime") == "2002-02-02T12:00:00Z");
        CHECK(dates.back().at("role") == "due");
      } else {
        CHECK(task.at("description") == "Call for a second quote");
        CHECK(task.at("outcome") == "outstanding");
        CHECK(dates.empty());
      }
    }
    const auto& history = result.at("history");
    REQUIRE_FALSE(history.empty());
    CHECK(history.front().at("change") == "attached");
    for (const auto& entry : history) {
      CHECK(entry.size() == 2);
      CHECK(entry.contains("change"));
      CHECK(entry.at("saved_at").get<std::string>().ends_with("Z"));
    }
    CHECK(
        result.at("attachments") ==
        Json::array({{{"type", "document"}, {"label", "Garage quote.pdf"}}})
    );
    for (const auto& secret :
         {std::string("Private"), job.milestone_id, attachment.resource_id, root.string()})
      CHECK(result.dump().find(secret) == std::string::npos);
    CHECK(git.head_oid() == head);

    contract::update_card_milestone(
        context,
        "here",
        source,
        job.milestone_id,
        {.resolution = contract::MilestoneResolution{Outcome::Completed}}
    );
    const auto after = ask(source);
    const auto& items = after.at("milestones");
    const auto call = std::find_if(items.begin(), items.end(), [](const auto& item) {
      return item.at("description") == "Call for a second quote";
    });
    REQUIRE(call != items.end());
    CHECK(call->at("outcome") == "completed");
    CHECK(after.at("attachments") == result.at("attachments"));
  }

  SECTION("Unavailable Git history leaves the current records usable") {
    std::filesystem::rename(root / "here" / ".git", root / "offline");
    const auto result = ask(source);
    CHECK(result.at("unavailable") == Json::array({"history"}));
    CHECK_FALSE(result.contains("history"));
    CHECK(result.at("milestones").size() == 1);
    CHECK(result.dump().find(root.string()) == std::string::npos);
    CHECK_FALSE(std::filesystem::exists(root / "here" / ".git"));
  }

  SECTION("Only live neighbours in this project are offered for follow-up") {
    const auto child = note("Roof", source);
    const auto quote = note("Quote");
    const auto decision = note("Decision");
    const auto second = note("Private other work", child);
    const auto conversation = note("Private conversation");
    const auto removed = note("Private old bid");
    const auto foreign = contract::create_card(context, "away", {.title = "Private house"}).card_id;
    auto link = [&](const std::string& from, const std::string& to) {
      contract::NewLink ref{
          .target_type = contract::NewLinkTargetType::Card,
          .target_id = to,
          .label = "Private label"
      };
      if (to == foreign) ref.target_project_id = "away";
      contract::add_card_link(context, "here", from, ref);
    };
    link(source, quote);
    link(decision, source);
    link(source, child);
    link(source, conversation);
    link(source, removed);
    link(source, foreign);
    card::CardRepo(db).soft_delete(removed, 20, 20);
    db.exec("UPDATE cards SET card_type='thread' WHERE title='Private conversation';");
    const auto result = ask(source);
    const auto& related = result.at("related");
    REQUIRE(related.size() == 4);
    std::map<std::string, std::string> reasons;
    for (const auto& row : related)
      reasons[row.at("card_id").get<std::string>()] = row.at("relation");
    CHECK(reasons[house] == "parent");
    CHECK(reasons[quote] == "link");
    CHECK(reasons[decision] == "backlink");
    CHECK(reasons[child] == "child");
    for (const auto& secret : {second, conversation, removed, foreign, std::string("Private")})
      CHECK(result.dump().find(secret) == std::string::npos);
    for (const auto& id : {conversation, removed, foreign})
      CHECK(ask(id).contains("error"));
    CHECK(Json::parse(
              cloud.call("catch_up_card", {{"card_id", source}, {"project_id", "away"}}).output
    )
              .contains("error"));
    note("Renovation");
    CHECK(ask("Renovation").contains("error"));
  }

  SECTION("A full page prioritises unfinished work and reports each omitted section") {
    for (int i = 0; i < 6; ++i) {
      note("Bid " + std::to_string(i), source);
      const auto resource = contract::create_resource(
          context,
          "here",
          {.type = "document", .label = "Bid " + std::to_string(i)}
      );
      contract::attach_card_resource(context, "here", source, resource.resource_id);
      contract::add_card_milestone(
          context,
          "here",
          source,
          {.kind = "job",
           .description = "Done",
           .resolution = contract::MilestoneResolution{Outcome::Completed}}
      );
    }
    const auto result = ask(source);
    for (const auto* section : {"milestones", "related", "history", "attachments"}) {
      CHECK(result.at(section).size() == 5);
      const auto& more = result.at("more");
      CHECK(std::find(more.begin(), more.end(), section) != more.end());
    }
    CHECK(result.at("milestones").front().at("description") == "Call for a second quote");
    CHECK(ask(source).at("related") == result.at("related"));
  }

  SECTION("Blocking cloud AI leaves the same evidence available locally") {
    const auto before = ask(source);
    set_ai_project_access(db, nullptr, {"here", false});
    REQUIRE_THROWS_AS(ask(source), holder::ai::LookupError);
    const auto local = tools(LookupDestination::Local);
    const auto result = Json::parse(local.call("catch_up_card", {{"card_id", source}}).output);
    CHECK(result.at("milestones") == before.at("milestones"));
    CHECK(result.at("history") == before.at("history"));
    set_ai_project_access(db, nullptr, {"here", true});
  }
}
