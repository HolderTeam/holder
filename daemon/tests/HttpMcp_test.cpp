#include "http_test_helpers.h"

#include "api/McpConnections.h"
#include "platform/Fs.h"

#include <algorithm>
#include <atomic>
#include <string_view>
#include <tuple>

namespace {

namespace http = boost::beast::http;
using holder::api::GeneratedRequest;
using holder::api::GeneratedResponse;
using nlohmann::json;
constexpr auto version = "2026-07-28";

GeneratedRequest mcp_request(std::string method, json params = json::object()) {
  GeneratedRequest request{http::verb::post, "/mcp", 11};
  request.set(http::field::content_type, "application/json");
  request.set(http::field::accept, "application/json, text/event-stream");
  request.set(http::field::authorization, "Bearer mcp-test-token");
  request.set("Mcp-Protocol-Version", version);
  request.set("Mcp-Method", method);
  if (params.contains("name")) request.set("Mcp-Name", params.at("name").get<std::string>());
  params["_meta"] = {
      {"io.modelcontextprotocol/protocolVersion", version},
      {"io.modelcontextprotocol/clientCapabilities", json::object()}
  };
  request.body(
  ) = json{{"jsonrpc", "2.0"}, {"id", "test"}, {"method", method}, {"params", params}}.dump();
  request.prepare_payload();
  return request;
}

GeneratedResponse exchange(unsigned short port, GeneratedRequest request) {
  boost::asio::io_context context;
  boost::beast::tcp_stream stream(context);
  stream.connect({boost::asio::ip::make_address("127.0.0.1"), port});
  if (request.count(http::field::host) == 0) {
    request.set(http::field::host, "127.0.0.1:" + std::to_string(port));
  }
  http::write(stream, request);
  boost::beast::flat_buffer buffer;
  GeneratedResponse response;
  http::read(stream, buffer, response);
  return response;
}

json result(const GeneratedResponse& response) {
  INFO(response.body());
  REQUIRE(response.result() == http::status::ok);
  const auto body = json::parse(response.body());
  REQUIRE(body.at("id") == "test");
  REQUIRE(body.at("result").at("resultType") == "complete");
  return body.at("result");
}

} // namespace

TEST_CASE("Named MCP connections are local, read-only and independently revocable", "[http][mcp]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "allowed", (dir / "allowed").string());
  holder::test::create_project(db, "other", (dir / "other").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore cards(db, &fts);
  holder::test::create_card_fixture(cards, "card-1", "allowed", "Card", "Hello", 10);
  holder::test::create_card_fixture(cards, "card-2", "other", "Other", "Private", 11);
  const auto path = dir / "connections.json";
  std::atomic<long long> now{100};
  holder::api::McpConnections connections(path, [&] {
    return now.load();
  });
  holder::api::mcp::Access access{
      .token = "owner",
      .project_id = {},
      .server_version = "test",
      .select_project = true,
      .connections = &connections
  };
  holder::api::HttpServer
      server("127.0.0.1", 0, db, "owner", &cards, &fts, nullptr, nullptr, {}, access);
  const auto bound = server.start();
  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard guard(server, signals);
  const std::string route = "/mcp/connections";
  const auto manage = [&](http::verb method,
                          const json& body,
                          const std::string& id = "",
                          const std::string& token = "owner") {
    GeneratedRequest request{method, id.empty() ? route : route + "/" + id, 11};
    request.set(http::field::authorization, "Bearer " + token);
    request.set(http::field::content_type, "application/json");
    if (!body.is_null()) request.body() = body.dump();
    request.prepare_payload();
    return exchange(bound.port, request);
  };
  const auto call = [&](const std::string& token, const std::string& name, const json& args) {
    auto request = mcp_request("tools/call", {{"name", name}, {"arguments", args}});
    request.set(http::field::authorization, "Bearer " + token);
    return exchange(bound.port, request);
  };
  const json grant = {
      {"name", "Desk client"},
      {"project_id", "allowed"},
      {"expires_in_seconds", 60}
  };
  const auto issue = [&](json fields) {
    const auto response = manage(http::verb::post, fields);
    REQUIRE(response.result() == http::status::created);
    CHECK(response[http::field::cache_control] == "no-store");
    return json::parse(response.body()).at("data");
  };
  SECTION("The owner has to choose an exact project and an explicit lifetime") {
    for (const auto& patch :
         {json{{"name", "   "}},
          json{{"name", "two\nlines"}},
          json{{"expires_in_seconds", 0}},
          json{{"expires_in_seconds", 31536001}},
          json{{"allow_writes", true}}}) {
      auto bad = grant;
      bad.update(patch);
      CHECK(manage(http::verb::post, bad).result_int() == 400);
    }
    auto bad = grant;
    bad.erase("expires_in_seconds");
    CHECK(manage(http::verb::post, bad).result_int() == 400);
    bad = grant;
    bad["project_id"] = "missing";
    CHECK(manage(http::verb::post, bad).result_int() == 404);
    CHECK(manage(http::verb::post, grant, "", "other").result_int() == 401);
    GeneratedRequest browser{http::verb::post, route, 11};
    browser.set(http::field::authorization, "Bearer owner");
    browser.set(http::field::origin, "https://example.test");
    browser.set(http::field::content_type, "application/json");
    browser.body() = grant.dump();
    browser.prepare_payload();
    CHECK(exchange(bound.port, browser).result_int() == 503);
    CHECK_FALSE(std::filesystem::exists(path));
  }
  const auto first = issue(grant);
  const auto token = first.at("token").get<std::string>();
  const auto info = first.at("connection");
  const auto id = info.at("connection_id").get<std::string>();
  CHECK(info.at("name") == "Desk client");
  CHECK(info.at("access") == "read_only");
  CHECK(info.at("expires_at") == 160);
  CHECK(holder::core::RealFs{}.read_file(path).find(token) == std::string::npos);
  const auto listing = manage(http::verb::get, nullptr);
  CHECK(json::parse(listing.body()).at("data").at("connections") == json::array({info}));
  const json read = {{"card_id", "card-1"}};
  REQUIRE(
      result(call(token, "get_card", read)).at("structuredContent").at("data").at("content") ==
      "Hello"
  );
  SECTION("The token grants neither REST access nor another project's data") {
    CHECK(manage(http::verb::get, nullptr, "", token).result_int() == 401);
    CHECK(manage(http::verb::post, grant, "", token).result_int() == 401);
    CHECK(manage(http::verb::delete_, nullptr, id, token).result_int() == 401);
    CHECK(result(call(token, "get_card", {{"card_id", "card-2"}})).at("isError") == true);
    CHECK(
        result(call(token, "get_card", {{"project_id", "other"}, {"card_id", "card-2"}})
        ).at("isError") == true
    );
    CHECK(
        result(
            call(
                token,
                "resolve_card_reference",
                {{"request", {{"project_id", "other"}, {"reference", "Other"}, {"scope", "live"}}}}
            )
        ).at("isError") == true
    );
    CHECK(call(token, "trash_card", read).result_int() == 400);
    CHECK(call(token, "create_mcp_connection", grant).result_int() == 400);
    CHECK(call(id, "get_card", read).result_int() == 401);
    auto request = mcp_request("tools/list");
    request.set(http::field::authorization, "Bearer " + token);
    const auto tools = result(exchange(bound.port, request)).at("tools");
    REQUIRE_FALSE(tools.empty());
    for (const auto& tool : tools)
      CHECK(tool.at("annotations").at("readOnlyHint") == true);
    request.insert(http::field::authorization, "Bearer owner");
    CHECK(exchange(bound.port, request).result_int() == 401);
  }
  SECTION("Expiry takes effect at the deadline, including for an existing client") {
    now = 159;
    CHECK(call(token, "get_card", read).result_int() == 200);
    now = 160;
    CHECK(call(token, "get_card", read).result_int() == 401);
    CHECK(json::parse(manage(http::verb::get, nullptr).body()).at("data").at("connections").empty()
    );
  }
  SECTION("Revoking by ID keeps another connection with the same name") {
    auto other = grant;
    other["project_id"] = "other";
    other["expires_in_seconds"] = nullptr;
    const auto second = issue(other);
    CHECK(second.at("connection").at("expires_at").is_null());
    REQUIRE(second.at("token") != token);
    for (int i = 0; i < 2; ++i) {
      const auto response = manage(http::verb::delete_, nullptr, id);
      CHECK(
          json::parse(response.body()).at("data").at("connections") ==
          json::array({second.at("connection")})
      );
      CHECK(call(token, "get_card", read).result_int() == 401);
    }
    now = 99999;
    const auto other_token = second.at("token").get<std::string>();
    CHECK(result(call(other_token, "get_card", {{"card_id", "card-2"}})).at("isError") == false);
    holder::api::McpConnections restarted(path, [&] {
      return now.load();
    });
    CHECK_FALSE(restarted.authenticate(token));
    REQUIRE(restarted.authenticate(other_token));
    CHECK(restarted.authenticate(other_token)->project_id == "other");
  }
  SECTION("An unreadable list refuses access and cannot be overwritten by a grant") {
    holder::core::RealFs{}.write_file(path, "broken");
    CHECK(call(token, "get_card", read).result_int() == 401);
    CHECK(manage(http::verb::get, nullptr).result_int() == 503);
    CHECK(manage(http::verb::post, grant).result_int() == 503);
    CHECK(holder::core::RealFs{}.read_file(path) == "broken");
    CHECK(
        result(call("owner", "get_card", {{"project_id", "allowed"}, {"card_id", "card-1"}})
        ).at("isError") == false
    );
  }
}

TEST_CASE("Live MCP shares daemon reads and applies its own access policy", "[http][mcp]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "allowed", (dir / "allowed").string());
  holder::test::create_project(db, "other", (dir / "other").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore cards(db, &fts);
  holder::test::create_card_fixture(cards, "card-1", "allowed", "Card", "Hello", 10);
  holder::test::create_card_fixture(cards, "card-2", "other", "Other", "Private", 11);
  holder::test::create_card_fixture(cards, "card-3", "allowed", "Second", "More", 12);

  holder::api::HttpServer server(
      "127.0.0.1",
      0,
      db,
      "rest-test-token",
      &cards,
      &fts,
      nullptr,
      nullptr,
      {},
      holder::api::mcp::Access{"mcp-test-token", "allowed", "test"}
  );
  const auto bound = server.start();
  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard guard(server, signals);

  auto request = mcp_request("server/discover");
  CHECK(result(exchange(bound.port, request)).at("supportedVersions").at(0) == version);
  const auto listed = result(exchange(bound.port, mcp_request("tools/list")));
  const auto& tools = listed.at("tools");
  CHECK(tools.size() == 59);
  const auto tool_named = [&](std::string_view name) {
    return std::ranges::find_if(tools, [name](const json& tool) {
      return std::string_view{tool.at("name").get_ref<const std::string&>()} == name;
    });
  };
  const auto get_translation = tool_named("get_translation");
  REQUIRE(get_translation != tools.end());
  CHECK(get_translation->at("annotations").at("readOnlyHint") == true);
  const auto attachments = tool_named("list_card_attachments");
  REQUIRE(attachments != tools.end());
  CHECK(attachments->at("annotations").at("readOnlyHint") == true);
  const auto reference_candidates = tool_named("list_card_reference_candidates");
  REQUIRE(reference_candidates != tools.end());
  CHECK(reference_candidates->at("annotations").at("readOnlyHint") == true);
  const auto people = tool_named("search_identities");
  REQUIRE(people != tools.end());
  CHECK(people->at("annotations").at("readOnlyHint") == true);
  const auto briefing = tool_named("get_identity_briefing");
  REQUIRE(briefing != tools.end());
  CHECK(briefing->at("annotations").at("readOnlyHint") == true);
  for (const auto* name :
       {"get_identity_group",
        "list_resource_attributions",
        "list_identity_attributions",
        "list_git_authors",
        "list_git_contributors",
        "list_git_author_claims",
        "list_contributor_accounts",
        "resolve_git_author"}) {
    const auto lookup = tool_named(name);
    REQUIRE(lookup != tools.end());
    CHECK(lookup->at("annotations").at("readOnlyHint") == true);
  }
  CHECK(tool_named("get_my_identity") == tools.end());
  CHECK(tool_named("get_my_commit_author") == tools.end());
  CHECK(tool_named("set_my_commit_author") == tools.end());
  const auto milestones = tool_named("list_identity_milestones");
  REQUIRE(milestones != tools.end());
  CHECK(milestones->at("annotations").at("readOnlyHint") == true);
  CHECK(tool_named("create_translation") == tools.end());
  CHECK(tool_named("create_identity") == tools.end());
  CHECK(tool_named("add_claim") == tools.end());
  CHECK(tool_named("add_resource_attribution") == tools.end());
  CHECK(tool_named("confirm_git_author") == tools.end());
  CHECK(tool_named("apply_git_author_review") == tools.end());
  CHECK(tool_named("propose_identity_match") == tools.end());
  CHECK(tool_named("decide_identity_match") == tools.end());
  CHECK(tool_named("withdraw_claim") == tools.end());
  CHECK(tool_named("set_preferred_name") == tools.end());
  CHECK(listed.at("ttlMs") == 0);
  CHECK(listed.at("cacheScope") == "private");

  const auto read_card = [&](std::string project, std::string card) {
    return result(exchange(
        bound.port,
        mcp_request(
            "tools/call",
            {{"name", "get_card"}, {"arguments", {{"project_id", project}, {"card_id", card}}}}
        )
    ));
  };
  const auto mcp_card = read_card("allowed", "card-1");
  const auto rest_card = holder::test::http_json_request(
      bound.bind,
      bound.port,
      "rest-test-token",
      http::verb::get,
      "/projects/allowed/cards/card-1",
      nullptr,
      http::status::ok
  );
  CHECK(mcp_card.at("structuredContent").at("data") == rest_card.at("data"));
  CHECK(read_card("other", "card-2").at("isError") == true);

  // Text tools read nothing of the user's: they take text, not a project, and answer as HTTP does.
  const auto tokenize = tool_named("tokenize");
  REQUIRE(tokenize != tools.end());
  CHECK(tokenize->at("annotations").at("readOnlyHint") == true);
  CHECK_FALSE(tokenize->at("inputSchema").at("properties").contains("project_id"));
  REQUIRE(tool_named("segment") != tools.end());
  REQUIRE(tool_named("extract_keyphrases") != tools.end());
  const auto call_text = [&](std::string name, json arguments) {
    return result(
        exchange(bound.port, mcp_request("tools/call", {{"name", name}, {"arguments", arguments}}))
    );
  };
  for (const auto& [name, request, path] :
       {std::tuple{
            "tokenize",
            json{{"text", "The cats ran."}, {"language", "en"}, {"scheme", "stems"}},
            "/text/tokenize"
        },
        std::tuple{"segment", json{{"text", "The cats ran."}, {"language", "en"}}, "/text/segment"},
        std::tuple{
            "extract_keyphrases",
            json{
                {"text", "The cats ran. Cats ran again."},
                {"language", "en"},
                {"format", "plain"}
            },
            "/text/keyphrases"
        }}) {
    INFO(name);
    const auto rest = holder::test::http_json_request(
        bound.bind,
        bound.port,
        "rest-test-token",
        http::verb::post,
        path,
        request,
        http::status::ok
    );
    CHECK(
        call_text(name, {{"request", request}}).at("structuredContent").at("data") ==
        rest.at("data")
    );
    CHECK(call_text(name, {{"request", request}, {"project_id", "allowed"}}).at("isError") == true);
    CHECK(call_text(name, json::object()).at("isError") == true);
  }

  const auto list_extractions = [&](json arguments) {
    return result(exchange(
        bound.port,
        mcp_request("tools/call", {{"name", "list_asset_extractions"}, {"arguments", arguments}})
    ));
  };
  const auto extractions = list_extractions({{"asset_id", "example"}});
  CHECK(extractions.at("structuredContent").at("data") == json::array());
  CHECK(list_extractions({{"project_id", "other"}, {"asset_id", "example"}}).at("isError") == true);

  const auto list_cards = [&](json arguments) {
    return result(exchange(
        bound.port,
        mcp_request("tools/call", {{"name", "list_cards"}, {"arguments", arguments}})
    ));
  };
  auto filters = json{{"project_id", "allowed"}, {"limit", 1}, {"include_child_count", true}};
  const auto first_page = list_cards(filters).at("structuredContent").at("data");
  REQUIRE(first_page.at("items").size() == 1);
  const auto& first = first_page.at("items").at(0);
  CHECK(first.at("card_id") == "card-1");
  CHECK(first.at("child_count") == 0);
  CHECK_FALSE(first.contains("content"));
  filters["cursor"] = first_page.at("next_cursor");
  const auto second_page = list_cards(filters).at("structuredContent").at("data");
  REQUIRE(second_page.at("items").size() == 1);
  CHECK(second_page.at("items").at(0).at("card_id") == "card-3");
  CHECK(second_page.at("next_cursor").is_null());

  const auto updated = list_cards(
      {{"project_id", "allowed"}, {"order", "updated_desc"}, {"parent", "roots"}, {"tag", nullptr}}
  );
  CHECK(updated.at("structuredContent").at("data").at("items").at(0).at("card_id") == "card-3");
  CHECK(list_cards({{"project_id", "other"}}).at("isError") == true);
  CHECK(list_cards({{"project_id", "allowed"}, {"limit", 101}}).at("isError") == true);
  CHECK(list_cards({{"project_id", "allowed"}, {"include_content", true}}).at("isError") == true);
  CHECK(list_cards({{"project_id", "allowed"}, {"include_child_count", 1}}).at("isError") == true);
  CHECK(list_cards({{"project_id", "allowed"}, {"order", "unknown"}}).at("isError") == true);
  CHECK(list_cards({{"project_id", nullptr}}).at("isError") == true);

  const auto resource =
      holder::test::http_json_request(
          bound.bind,
          bound.port,
          "rest-test-token",
          http::verb::post,
          "/projects/allowed/resources",
          {{"resource_id", "resource-1"}, {"type", "book"}, {"label", "A reference"}},
          http::status::created
      )
          .at("data");
  holder::test::http_json_request(
      bound.bind,
      bound.port,
      "rest-test-token",
      http::verb::put,
      "/projects/allowed/cards/card-3/resources/resource-1",
      nullptr,
      http::status::ok
  );

  const auto add_link = [&](const std::string& source_project,
                            const std::string& source_id,
                            const std::string& target_project,
                            const std::string& target_id) {
    holder::test::http_json_request(
        bound.bind,
        bound.port,
        "rest-test-token",
        http::verb::post,
        "/projects/" + source_project + "/cards/" + source_id + "/links",
        {{"target_type", "card"}, {"target_project_id", target_project}, {"target_id", target_id}},
        http::status::ok
    );
  };
  add_link("allowed", "card-1", "allowed", "card-3");
  add_link("allowed", "card-1", "other", "card-2");
  add_link("allowed", "card-3", "allowed", "card-1");
  add_link("other", "card-2", "allowed", "card-1");

  const auto query_card = [&](const std::string& name, json arguments) {
    return result(
        exchange(bound.port, mcp_request("tools/call", {{"name", name}, {"arguments", arguments}}))
    );
  };
  const auto selection = json{{"project_id", "allowed"}, {"card_id", "card-1"}};
  CHECK(query_card("list_identities", {{"project_id", "other"}}).at("isError") == true);
  const auto accounts = [&](const std::string& project) {
    return query_card("list_contributor_accounts", {{"project_id", project}, {"as_of", 42}});
  };
  CHECK(accounts("other").at("isError") == true);
  CHECK(accounts("allowed").at("structuredContent").at("data").at("items").empty());
  CHECK(
      query_card("search_identities", {{"project_id", "other"}, {"q", "alice"}}).at("isError") ==
      true
  );
  CHECK(query_card("list_identities", {{"project_id", "allowed"}})
            .at("structuredContent")
            .at("data")
            .at("items")
            .empty());
  auto resource_revision = json{{"project_id", "allowed"}, {"resource_id", "resource-1"}};
  const auto revision_page =
      query_card("list_resource_history", resource_revision).at("structuredContent").at("data");
  REQUIRE(revision_page.at("revisions").size() == 1);
  resource_revision["oid"] = revision_page.at("revisions").at(0).at("oid");
  const auto saved_resource = query_card("get_resource_history_snapshot", resource_revision)
                                  .at("structuredContent")
                                  .at("data");
  CHECK(saved_resource.at("snapshot").at("label") == "A reference");
  resource_revision["project_id"] = "other";
  CHECK(query_card("get_resource_history_snapshot", resource_revision).at("isError") == true);
  CHECK(
      query_card("list_card_resources", {{"card_id", "card-3"}})
          .at("structuredContent")
          .at("data") == json::array({resource})
  );
  CHECK(query_card("list_card_resources", {{"card_id", "card-2"}}).at("isError") == true);
  const auto outgoing = query_card("list_card_links", selection).at("structuredContent").at("data");
  REQUIRE(outgoing.size() == 1);
  CHECK(outgoing.at(0).at("target_id") == "card-3");
  CHECK(outgoing.at(0).at("target_project_id") == "allowed");
  const auto incoming =
      query_card("list_card_backlinks", selection).at("structuredContent").at("data");
  REQUIRE(incoming.size() == 1);
  CHECK(incoming.at(0).at("source_id") == "card-3");
  CHECK(incoming.at(0).at("source_project_id") == "allowed");
  auto external_scope = selection;
  external_scope["scope"] = "external";
  CHECK(query_card("list_card_backlinks", external_scope).at("isError") == true);
  auto deleted_scope = selection;
  deleted_scope["include_deleted"] = true;
  CHECK(query_card("list_card_links", deleted_scope).at("isError") == true);
  CHECK(query_card("list_card_backlinks", deleted_scope).at("isError") == true);
  const auto resource_selection = json{{"project_id", "allowed"}, {"resource_id", "resource-1"}};
  const auto resource_incoming =
      query_card("list_resource_backlinks", resource_selection).at("structuredContent").at("data");
  REQUIRE(resource_incoming.size() == 1);
  CHECK(resource_incoming.at(0).at("source_id") == "card-3");
  CHECK(resource_incoming.at(0).at("source_project_id") == "allowed");
  auto deleted_resource_scope = resource_selection;
  deleted_resource_scope["include_deleted"] = true;
  CHECK(query_card("list_resource_backlinks", deleted_resource_scope).at("isError") == true);
  CHECK(
      query_card("list_card_links", {{"project_id", "other"}, {"card_id", "card-2"}})
          .at("isError") == true
  );
  const auto breadcrumbs =
      query_card("get_card_breadcrumbs", selection).at("structuredContent").at("data");
  CHECK(breadcrumbs.back().at("id") == "card-1");
  CHECK(query_card("list_card_milestones", selection).at("structuredContent").at("data").empty());
  const json milestone_body{{"dates", json::array({{{"role", "due"}, {"date", "2026-12-01"}}})}};
  for (const auto* path :
       {"/projects/allowed/cards/card-1/milestones", "/projects/other/cards/card-2/milestones"}) {
    holder::test::http_json_request(
        bound.bind,
        bound.port,
        "rest-test-token",
        http::verb::post,
        path,
        milestone_body,
        http::status::created
    );
  }
  const json window{{"first_day", "2026-12-01"}, {"last_day", "2026-12-02"}, {"time_zone", "UTC"}};
  const auto calendar = query_card("get_calendar", window).at("structuredContent").at("data");
  REQUIRE(calendar.at("milestones").size() == 1);
  CHECK(calendar.at("milestones").at(0).at("card_id") == "card-1");
  const auto rest_calendar = holder::test::http_json_request(
      bound.bind,
      bound.port,
      "rest-test-token",
      http::verb::get,
      "/projects/allowed/calendar?first_day=2026-12-01&last_day=2026-12-02&time_zone=UTC",
      nullptr,
      http::status::ok
  );
  CHECK(calendar == rest_calendar.at("data"));
  auto denied_window = window;
  denied_window["project_id"] = "other";
  CHECK(query_card("get_calendar", denied_window).at("isError") == true);
  auto invalid_window = window;
  invalid_window["first_day"] = "2026-02-30";
  CHECK(query_card("get_calendar", invalid_window).at("isError") == true);
  CHECK(query_card("list_project_tags", {{"project_id", "allowed"}})
            .at("structuredContent")
            .at("data")
            .empty());

  holder::test::http_json_request(
      bound.bind,
      bound.port,
      "rest-test-token",
      http::verb::delete_,
      "/projects/allowed/cards/card-3",
      nullptr,
      http::status::ok
  );
  CHECK(query_card("list_card_links", selection).at("structuredContent").at("data").empty());
  CHECK(query_card("list_card_backlinks", selection).at("structuredContent").at("data").empty());
  CHECK(query_card("list_resource_backlinks", resource_selection)
            .at("structuredContent")
            .at("data")
            .empty());
  const auto rest_resource_incoming = holder::test::http_json_request(
      bound.bind,
      bound.port,
      "rest-test-token",
      http::verb::get,
      "/projects/allowed/resources/resource-1/backlinks?include_deleted=true",
      nullptr,
      http::status::ok
  );
  CHECK(rest_resource_incoming.at("data") == resource_incoming);

  request.set(http::field::authorization, "Bearer rest-test-token");
  CHECK(exchange(bound.port, request).result() == http::status::unauthorized);
  const GeneratedRequest rest_get{http::verb::get, "/projects/allowed/cards/card-1", 11};
  auto rest = rest_get;
  rest.set(http::field::authorization, "Bearer mcp-test-token");
  CHECK(exchange(bound.port, rest).result() == http::status::unauthorized);

  request = mcp_request("tools/list");
  request.set(http::field::origin, "http://example.invalid");
  CHECK(exchange(bound.port, request).result() == http::status::forbidden);
  request.erase(http::field::origin);
  request.set(http::field::host, "example.invalid");
  CHECK(exchange(bound.port, request).result() == http::status::forbidden);
  request.erase(http::field::host);
  request.set("Mcp-Method", "tools/call");
  const auto mismatched = exchange(bound.port, request);
  CHECK(mismatched.result() == http::status::bad_request);
  CHECK(json::parse(mismatched.body()).at("error").at("code") == -32020);

  request = mcp_request("tools/list");
  auto invalid_version = json::parse(request.body());
  invalid_version["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = 123;
  request.body() = invalid_version.dump();
  request.prepare_payload();
  const auto non_string = exchange(bound.port, request);
  CHECK(non_string.result() == http::status::bad_request);
  CHECK(json::parse(non_string.body()).at("error").at("code") == -32020);
}

TEST_CASE("Live MCP is opt-in", "[http][mcp]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::api::HttpServer server("127.0.0.1", 0, db, "rest-test-token", nullptr, nullptr);
  const auto bound = server.start();
  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard guard(server, signals);
  auto request = mcp_request("tools/list");
  request.set(http::field::authorization, "Bearer rest-test-token");
  CHECK(exchange(bound.port, request).result() == http::status::not_found);
}
