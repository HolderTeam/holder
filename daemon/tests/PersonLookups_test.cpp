#include "api/AiRuns.h"
#include "api/ProjectLookups.h"
#include "api/support/CloudClient.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/LinkRepo.h"
#include "http_test_helpers.h"
#include "platform/DeviceConfigStore.h"

TEST_CASE(
    "Assistant lookups distinguish promises from participation",
    "[project-lookups][people]"
) {
  using namespace holder;
  using namespace holder::api;
  using Role = contract::MilestonePersonRole;
  using Outcome = contract::MilestoneResolutionOutcome;
  using Json = nlohmann::json;

  const auto root = test::make_temp_dir();
  test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string());
  auto db = test::open_db_with_schema(root / "holder.db");
  core::initialize_device_config(db, root / "device.json");
  test::create_project(db, "here", (root / "here").string());
  test::create_project(db, "away", (root / "away").string());
  index::FtsIndexer fts(db);
  holder_context context(db, fts);
  auto person = [&](const std::string& name, const std::string& project = "here") {
    const auto id = contract::create_identity(context, project).identity_id;
    contract::NewClaim claim;
    claim.subject = {contract::ClaimReferenceObjectType::Identity, id};
    claim.property = "known_as";
    claim.value = contract::ClaimText{contract::ClaimTextKind::Text, name};
    contract::add_claim(context, project, claim);
    return id;
  };
  const auto me = person("Private name");
  const auto alice = person("Alice Green");
  const auto bob = person("Bob");
  person("Alice Elsewhere", "away");
  const auto source =
      contract::create_card(context, "here", {.title = "Letters", .content = "Private body"})
          .card_id;
  auto record = [&](const std::string& description,
                    std::vector<contract::MilestonePerson> people,
                    std::vector<contract::MilestoneDate> dates = {},
                    Outcome state = Outcome::Outstanding,
                    const std::string& kind = "task") {
    contract::NewMilestone milestone;
    milestone.kind = kind;
    milestone.description = description;
    milestone.dates = dates;
    milestone.people = people;
    milestone.resolution = contract::MilestoneResolution{state};
    contract::add_card_milestone(context, "here", source, milestone);
  };
  const std::vector<contract::MilestonePerson> to_alice{
      {me, Role::Responsible},
      {alice, Role::PromisedTo}
  };
  record("Send catalogue", to_alice);
  auto tools = [&](LookupDestination destination = LookupDestination::Cloud) {
    return project_lookups(destination, db, &fts, "here", [](std::string) {
    });
  };
  const Json question{{"name", "Alice"}, {"topic", "user_owes"}};
  const auto cloud = tools();
  auto ask = [&](const Json& query) {
    return Json::parse(cloud.call("lookup_person", query).output);
  };

  SECTION("An unavailable viewer never widens the query to all promises") {
    const auto result = ask(question);
    CHECK(
        result.at("ask_user").get<std::string>().find("holderctl me choose") != std::string::npos
    );
    CHECK_FALSE(result.contains("items"));
    CHECK(cloud.exhausted());
    return;
  }
  REQUIRE(contract::set_my_identity(context, "here", {std::nullopt, me}).available);

  SECTION("Only the requested evidence reaches the selected provider after a tool call") {
    using namespace holder::api::support;
    CloudProviderConfig provider{};
    provider.kind = "generic_responses";
    provider.auth_type = "bearer_header";
    CloudModelConfig model{};
    model.endpoint = "/fixture";
    int requests = 0;
    struct Cleanup {
      ~Cleanup() { clear_cloud_transport_post_override_for_tests(); }
    } cleanup;
    set_cloud_transport_post_override_for_tests([&](const auto&,
                                                    const auto&,
                                                    const auto&,
                                                    const std::string& body,
                                                    int* status,
                                                    std::string* reply,
                                                    auto*) {
      const auto request = Json::parse(body);
      ++requests;
      REQUIRE(requests <= 2);
      for (const auto& secret : {me, alice, bob, std::string("Private")})
        CHECK(body.find(secret) == body.npos);
      *status = 200;
      if (requests == 1) {
        CHECK(body.find("Send catalogue") == body.npos);
        CHECK(body.find("Alice Green") == body.npos);
        const Json call{
            {"type", "function_call"},
            {"name", "lookup_person"},
            {"arguments", question.dump()},
            {"call_id", "call"}
        };
        *reply = Json{{"output", Json::array({call})}}.dump();
      } else {
        const auto& output = request.at("input").back();
        CHECK(output.at("type") == "function_call_output");
        const auto result = Json::parse(output.at("output").get<std::string>());
        REQUIRE(result.at("items").size() == 1);
        const auto& item = result.at("items").front();
        CHECK(item.at("description") == "Send catalogue");
        CHECK(item.at("card_id") == source);
        *reply = Json{{"output_text", "Send the catalogue [[" + source + "]]"}}.dump();
      }
      return true;
    });
    std::string error;
    const auto answer = run_cloud_model(
        provider,
        model,
        "test",
        "What did I promise Alice?",
        &error,
        nullptr,
        &cloud
    );
    CHECK(requests == 2);
    CHECK(answer == "Send the catalogue [[" + source + "]]");
  }

  SECTION("Only outstanding work between these people, including undated and overdue work") {
    record("Pay deposit", to_alice, {{"due", "2001-01-01", {}}, {"private", "2001-02-01", {}}});
    record("Already sent", to_alice, {}, Outcome::Completed);
    record("Other job", {{bob, Role::Responsible}, {alice, Role::PromisedTo}});
    record("Get slides", {{me, Role::PromisedTo}, {alice, Role::Responsible}});
    record(
        "Only an invitation",
        {{me, Role::Participant}, {alice, Role::Participant}, {bob, Role::Participant}},
        {{"start", "2000-01-01", {}}},
        Outcome::Outstanding,
        "meeting"
    );

    git::GitRepo git;
    git.open_or_init(root / "here");
    const auto head = git.head_oid();
    const auto result = ask(question);
    CHECK(result.at("person") == "Alice Green");
    CHECK(result.at("more") == false);
    const auto& items = result.at("items");
    REQUIRE(items.size() == 2);
    for (const auto& item : items) {
      CHECK(item.at("card_id") == source);
      CHECK(item.at("title") == "Letters");
      if (item.at("description") == "Send catalogue")
        CHECK(item.at("dates").empty());
      else {
        CHECK(item.at("description") == "Pay deposit");
        CHECK(item.at("dates") == Json::array({{{"role", "due"}, {"date", "2001-01-01"}}}));
      }
    }
    const auto incoming = ask({{"name", "Alice"}, {"topic", "person_owes"}});
    REQUIRE(incoming.at("items").size() == 1);
    CHECK(incoming.at("items").front().at("description") == "Get slides");
    const auto meetings = ask({{"name", "Alice"}, {"topic", "meetings"}});
    REQUIRE(meetings.at("items").size() == 1);
    CHECK(meetings.at("items").front().at("dates").front().at("role") == "start");
    for (const auto& data : {result, incoming, meetings}) {
      for (const auto& secret : {me, alice, bob, std::string("Private")})
        CHECK(data.dump().find(secret) == std::string::npos);
    }
    CHECK(git.head_oid() == head);
  }

  SECTION("Ask which Alice before sharing any of their records") {
    person("Alice Brown");
    const auto result = ask(question);
    CHECK(result.contains("ask_user"));
    CHECK(result.at("names").size() == 2);
    CHECK_FALSE(result.contains("items"));
    CHECK(result.dump().find("catalogue") == std::string::npos);
    CHECK(cloud.exhausted());
    const Json specific{{"name", "Alice Green"}, {"topic", "user_owes"}};
    CHECK(ask(specific).contains("error"));
    CHECK(Json::parse(tools().call("lookup_person", specific).output).at("items").size() == 1);
  }

  SECTION("Somebody who is just called Alice can be picked") {
    const auto plain = person("Alice");
    record("Return ladder", {{me, Role::Responsible}, {plain, Role::PromisedTo}});
    CHECK(ask(question).at("names").size() == 2);
    auto lookup = [&](const std::string& name, const Json& picked) {
      const Json arguments{{"name", name}, {"topic", "user_owes"}, {"picked", picked}};
      return Json::parse(tools().call("lookup_person", arguments).output);
    };
    CHECK(lookup("Alice", false).contains("ask_user"));
    const auto result = lookup("Alice", true);
    CHECK(result.at("person") == "Alice");
    REQUIRE(result.at("items").size() == 1);
    CHECK(result.at("items").front().at("description") == "Return ladder");
    CHECK(lookup("Alice Green", true).at("items").front().at("description") == "Send catalogue");
    CHECK(lookup("Ali", true).contains("ask_user"));
    CHECK(lookup("Alice", "yes").contains("error"));
    person("Alice");
    CHECK(lookup("Alice", true).contains("ask_user"));
  }

  SECTION("The model cannot change project, viewer, counterpart or scope") {
    for (const auto* field : {"viewer_id", "project_id", "counterpart_id", "limit"}) {
      auto invalid = question;
      invalid[field] = "away";
      CHECK(ask(invalid).contains("error"));
    }
    CHECK(ask({{"name", "Alice"}, {"topic", "everything"}}).contains("error"));
    CHECK(ask({{"name", "Elsewhere"}, {"topic", "meetings"}}).contains("error"));
  }

  SECTION("Words in a linked card are insufficient to identify someone") {
    card::LinkRepo(db).upsert_links(
        "here",
        source,
        {{"here", source, alice, "identity", "mentions", std::nullopt, 10, std::nullopt}}
    );
    const auto matches = contract::search_identities(context, "here", "Letters", 5, std::nullopt);
    REQUIRE(matches.items.size() == 1);
    CHECK(ask({{"name", "Letters"}, {"topic", "user_owes"}}).contains("error"));
  }

  SECTION("Deleted sources cannot supply promises") {
    card::CardRepo(db).soft_delete(source, 20, 20);
    CHECK(ask(question).at("items").empty());
  }

  SECTION("An assistant conversation cannot supply promises") {
    db.exec("UPDATE cards SET card_type='ai' WHERE project_id='here';");
    const auto result = ask(question);
    CHECK(result.at("items").empty());
    CHECK(result.at("more") == true);
  }

  SECTION("Long descriptions stop at a character boundary") {
    const auto prefix = std::string(511, 'a');
    record(prefix + "🐦private tail", to_alice);
    const auto result = ask(question);
    REQUIRE(result.at("items").size() == 2);
    for (const auto& item : result.at("items")) {
      if (item.at("description") == "Send catalogue") continue;
      CHECK(item.at("description") == prefix);
      CHECK(item.at("truncated") == true);
    }
  }

  SECTION("Cloud restrictions leave local lookups available, with a visible limit") {
    for (int i = 0; i < 5; ++i)
      record("More tasks", to_alice);
    set_ai_project_access(db, nullptr, {"here", false});
    REQUIRE_THROWS_AS(ask(question), holder::ai::LookupError);
    const auto local = tools(LookupDestination::Local);
    const auto result = Json::parse(local.call("lookup_person", question).output);
    CHECK(result.at("items").size() == 5);
    CHECK(result.at("more") == true);
    set_ai_project_access(db, nullptr, {"here", true});
  }
}
