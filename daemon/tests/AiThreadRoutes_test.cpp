#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/AiThreadRepo.h"
#include "api/GeneratedRoutes.h"
#include "card/CardRepo.h"
#include "http_test_helpers.h"
#include "model/Card.h"

#include <boost/beast/http.hpp>
#include <nlohmann/json.hpp>

#include <fstream>
#include <functional>
#include <string>
#include <utility>

namespace {

namespace http = boost::beast::http;

struct Routed {
  bool handled;
  http::status status;
  nlohmann::json body;
};

Routed route(
    holder::platform::Db& db,
    http::verb method,
    const std::string& target,
    const std::string& body = "",
    std::function<std::string()> uuid_v4 =
        [] {
          return std::string("generated-id");
        }
) {
  http::request<http::string_body> req{method, target, 11};
  req.body() = body;
  http::response<http::string_body> res;
  if (!holder::api::dispatch_generated_routes(
          req,
          res,
          db,
          nullptr,
          nullptr,
          nullptr,
          nullptr,
          std::move(uuid_v4),
          {}
      )) {
    return {false, {}, {}};
  }
  return {true, res.result(), nlohmann::json::parse(res.body())};
}

void create_card(holder::platform::Db& db, const std::string& card_id) {
  holder::model::Card card;
  card.card_id = card_id;
  card.project_id = "proj-1";
  card.title = "Linked";
  card.rel_path = "cards/" + card_id + ".md";
  card.created_at = 5;
  card.updated_at = 5;
  holder::card::CardRepo(db).create(card);
}

} // namespace

TEST_CASE("AI thread reads validate and report failures", "[http][ai][threads]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");

  for (const std::string target : {"/ai/threads", "/ai/threads?project_id="}) {
    CAPTURE(target);
    const auto listed = route(db, http::verb::get, target);
    REQUIRE(listed.status == http::status::bad_request);
    REQUIRE(listed.body["error"]["code"] == "bad_request");
  }
  const auto empty = route(db, http::verb::get, "/ai/threads?project_id=missing");
  REQUIRE(empty.status == http::status::ok);
  REQUIRE(empty.body == nlohmann::json{{"ok", true}, {"data", nlohmann::json::array()}});

  const auto missing = route(db, http::verb::get, "/ai/threads/missing");
  REQUIRE(missing.status == http::status::not_found);
  REQUIRE(missing.body["error"]["message"] == "AI thread not found.");

  // Unrelated and empty-ID paths match no route, so the router answers 404.
  REQUIRE_FALSE(route(db, http::verb::get, "/ai/threadz").handled);
  REQUIRE_FALSE(route(db, http::verb::get, "/ai/threads/").handled);
  // A thread path with a method it does not have is a 405.
  const auto wrong = route(
      db,
      http::verb::post,
      "/ai/threads/11111111-1111-4111-8111-111111111111",
      R"({"title":"x"})"
  );
  REQUIRE(wrong.status == http::status::method_not_allowed);
  REQUIRE(wrong.body["error"]["code"] == "method_not_allowed");

  db.exec("PRAGMA foreign_keys = OFF; DROP TABLE cards;");
  REQUIRE(
      route(db, http::verb::get, "/ai/threads?project_id=proj-1").status ==
      http::status::internal_server_error
  );
  REQUIRE(
      route(db, http::verb::get, "/ai/threads/11111111-1111-4111-8111-111111111111").status ==
      http::status::internal_server_error
  );
}

TEST_CASE("AI thread create defaults, validates and reports conflicts", "[http][ai][threads]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "proj-1", (dir / "project").string());
  create_card(db, "card-1");

  const auto created = route(
      db,
      http::verb::post,
      "/ai/threads",
      R"({"project_id":"proj-1","title":"T","card_id":"card-1"})"
  );
  REQUIRE(created.status == http::status::created);
  REQUIRE(created.body["data"]["thread_id"] == "generated-id");
  const auto unlinked = route(
      db,
      http::verb::post,
      "/ai/threads",
      R"({"project_id":"proj-1","title":"U","thread_id":"22222222-2222-4222-8222-222222222222"})"
  );
  REQUIRE(unlinked.status == http::status::created);

  const auto listed = route(db, http::verb::get, "/ai/threads?project_id=proj-1");
  REQUIRE(listed.body["data"].size() == 2);
  for (const auto& thread : listed.body["data"]) {
    REQUIRE(thread.size() == 6);
    REQUIRE(thread["created_at"].get<long long>() > 0);
    REQUIRE(thread["updated_at"] == thread["created_at"]);
    if (thread["thread_id"] == "22222222-2222-4222-8222-222222222222")
      REQUIRE(thread["card_id"].is_null());
    if (thread["thread_id"] == "generated-id") REQUIRE(thread["card_id"] == "card-1");
  }

  const auto conflict = route(
      db,
      http::verb::post,
      "/ai/threads",
      R"({"project_id":"proj-1","title":"A","thread_id":"22222222-2222-4222-8222-222222222222"})"
  );
  REQUIRE(conflict.status == http::status::conflict);
  REQUIRE(conflict.body["error"]["code"] == "conflict");

  for (const std::string body :
       {R"({"project_id":"proj-1"})",
        "not-json",
        R"({"project_id":"missing","title":"A"})",
        R"({"project_id":"proj-1","title":"A","card_id":"missing"})"}) {
    CAPTURE(body);
    REQUIRE(route(db, http::verb::post, "/ai/threads", body).status == http::status::bad_request);
  }

  const auto failed = route(
      db,
      http::verb::post,
      "/ai/threads",
      R"({"project_id":"proj-1","title":"A"})",
      []() -> std::string {
        throw std::runtime_error("synthetic");
      }
  );
  REQUIRE(failed.status == http::status::internal_server_error);
}

TEST_CASE(
    "A Git lock refuses Assistant writes without changing the conversation",
    "[http][ai][threads][ai-lock]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "proj-1", (dir / "project").string());
  create_card(db, "card-1");
  const auto create =
      R"({"project_id":"proj-1","title":"Original","thread_id":"11111111-1111-4111-8111-111111111111"})";
  REQUIRE(route(db, http::verb::post, "/ai/threads", create).status == http::status::created);
  const auto new_thread =
      R"({"project_id":"proj-1","title":"New","thread_id":"22222222-2222-4222-8222-222222222222"})";
  // The message routes still serve the threads that came before conversations were cards.
  holder::ai::AiThreadRepo(db).create({"old-thread", "proj-1", std::nullopt, "Old", 1, 1});
  const auto message =
      R"({"message_id":"msg-1","thread_id":"old-thread","role":"user","source":"manual","content":"Hello"})";
  REQUIRE(route(db, http::verb::post, "/ai/messages", message).status == http::status::created);
  const auto threads = [&] {
    return route(db, http::verb::get, "/ai/threads?project_id=proj-1").body.at("data");
  };
  const auto before = threads();
  const auto lock = dir / "project" / ".git" / "index.lock";
  std::ofstream(lock) << "busy";
  const auto refused = [&](http::verb method, const std::string& path, const std::string& body = ""
                       ) {
    CAPTURE(method, path);
    const auto response = route(db, method, path, body);
    INFO(response.body.dump());
    REQUIRE(response.status == http::status::conflict);
    CHECK(response.body.at("error").at("code") == "repository_locked");
    CHECK(std::filesystem::exists(lock));
  };
  refused(http::verb::post, "/ai/threads", new_thread);
  const auto patch = R"({"title":"Renamed","card_id":"card-1","updated_at":42})";
  refused(http::verb::patch, "/ai/threads/11111111-1111-4111-8111-111111111111", patch);
  refused(http::verb::delete_, "/ai/threads/11111111-1111-4111-8111-111111111111");
  refused(
      http::verb::post,
      "/ai/messages/capture",
      R"({"project_id":"proj-1","prompt":"Q","response":"A"})"
  );
  refused(
      http::verb::post,
      "/ai/messages",
      R"({"thread_id":"old-thread","role":"user","source":"manual","content":"New"})"
  );
  refused(http::verb::patch, "/ai/messages/msg-1", R"({"content":"Changed"})");
  refused(http::verb::delete_, "/ai/messages/msg-1");
  const auto links = "/ai/messages/msg-1/links";
  const auto link = R"({"to_card_id":"card-1"})";
  refused(http::verb::post, links, link);
  CHECK(route(db, http::verb::get, links).body.at("data").empty());
  CHECK(threads() == before);
  CHECK(route(db, http::verb::get, "/ai/messages/msg-1").body.at("data").at("content") == "Hello");
  CHECK(
      route(db, http::verb::get, "/ai/messages?thread_id=old-thread").body.at("data").size() == 1
  );

  REQUIRE(std::filesystem::remove(lock));
  CHECK(route(db, http::verb::post, "/ai/threads", new_thread).status == http::status::created);
  CHECK(
      route(db, http::verb::patch, "/ai/threads/11111111-1111-4111-8111-111111111111", patch)
          .status == http::status::ok
  );
  REQUIRE(route(db, http::verb::post, links, link).status == http::status::created);
  std::ofstream(lock) << "busy";
  refused(http::verb::delete_, links, link);
  CHECK(route(db, http::verb::get, links).body.at("data").size() == 1);
  REQUIRE(std::filesystem::remove(lock));
  REQUIRE(route(db, http::verb::delete_, "/ai/messages/msg-1").status == http::status::ok);
  std::ofstream(lock) << "busy";
  refused(http::verb::post, "/ai/messages/msg-1/restore");
  REQUIRE(std::filesystem::remove(lock));
  CHECK(route(db, http::verb::post, "/ai/messages/msg-1/restore").status == http::status::ok);
}

TEST_CASE("An AI thread is a card, and deleting it puts it in the trash", "[http][ai][threads]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "proj-1", (dir / "project").string());
  // The ID names a file, so it can't lead out of the project.
  for (const std::string id :
       {"../../escape", "a/b/c/d", "abc", "C:\\x", "dots..", "generated-id"}) {
    CAPTURE(id);
    const auto body = nlohmann::json{{"project_id", "proj-1"}, {"title", "T"}, {"thread_id", id}};
    CHECK(
        route(db, http::verb::post, "/ai/threads", body.dump()).status == http::status::bad_request
    );
  }
  const auto create =
      R"({"project_id":"proj-1","title":"T","thread_id":"11111111-1111-4111-8111-111111111111"})";
  REQUIRE(route(db, http::verb::post, "/ai/threads", create).status == http::status::created);
  holder::test::create_reply(db, "11111111-1111-4111-8111-111111111111", "reply-1", "An answer");
  // A reply is not a conversation.
  CHECK(route(db, http::verb::get, "/ai/threads/reply-1").status == http::status::not_found);

  REQUIRE(
      route(db, http::verb::delete_, "/ai/threads/11111111-1111-4111-8111-111111111111").status ==
      http::status::ok
  );
  CHECK(route(db, http::verb::get, "/ai/threads?project_id=proj-1").body["data"].empty());
  const holder::card::CardRepo cards(db);
  CHECK(cards.get("11111111-1111-4111-8111-111111111111")->deleted_at);
  CHECK(cards.get("reply-1")->deleted_at);
}

TEST_CASE("AI thread update and delete", "[http][ai][threads]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "proj-1", (dir / "project").string());
  create_card(db, "card-1");
  holder::test::create_chat(db, "proj-1", "11111111-1111-4111-8111-111111111111", "T");
  const auto read = [&] {
    return route(db, http::verb::get, "/ai/threads/11111111-1111-4111-8111-111111111111")
        .body["data"];
  };

  REQUIRE(
      route(
          db,
          http::verb::patch,
          "/ai/threads/11111111-1111-4111-8111-111111111111",
          R"({"title":"X"})"
      )
          .status == http::status::bad_request
  );
  REQUIRE(
      route(db, http::verb::patch, "/ai/threads/11111111-1111-4111-8111-111111111111", "nope")
          .status == http::status::bad_request
  );
  REQUIRE(
      route(db, http::verb::patch, "/ai/threads/missing", R"({"updated_at":2})").status ==
      http::status::not_found
  );
  REQUIRE(
      route(
          db,
          http::verb::patch,
          "/ai/threads/11111111-1111-4111-8111-111111111111",
          R"({"updated_at":2,"card_id":"missing"})"
      )
          .status == http::status::bad_request
  );

  // Null leaves the title as it is, so nothing changes.
  REQUIRE(
      route(
          db,
          http::verb::patch,
          "/ai/threads/11111111-1111-4111-8111-111111111111",
          R"({"updated_at":99,"title":null})"
      )
          .status == http::status::ok
  );
  REQUIRE(read()["updated_at"] == 1);
  REQUIRE(read()["title"] == "T");

  REQUIRE(
      route(
          db,
          http::verb::patch,
          "/ai/threads/11111111-1111-4111-8111-111111111111",
          R"({"updated_at":100,"title":"Renamed","card_id":"card-1"})"
      )
          .status == http::status::ok
  );
  REQUIRE(read()["title"] == "Renamed");
  REQUIRE(read()["card_id"] == "card-1");
  REQUIRE(
      route(
          db,
          http::verb::patch,
          "/ai/threads/11111111-1111-4111-8111-111111111111",
          R"({"updated_at":101,"card_id":null})"
      )
          .status == http::status::ok
  );
  REQUIRE(read()["card_id"].is_null());

  const auto missing = route(db, http::verb::delete_, "/ai/threads/missing");
  REQUIRE(missing.status == http::status::not_found);
  REQUIRE(missing.body["error"]["message"] == "AI thread not found.");
  REQUIRE(
      route(db, http::verb::delete_, "/ai/threads/11111111-1111-4111-8111-111111111111").status ==
      http::status::ok
  );
  REQUIRE(
      route(db, http::verb::get, "/ai/threads/11111111-1111-4111-8111-111111111111").status ==
      http::status::not_found
  );

  db.exec("PRAGMA foreign_keys = OFF; DROP TABLE cards;");
  REQUIRE(
      route(db, http::verb::delete_, "/ai/threads/11111111-1111-4111-8111-111111111111").status ==
      http::status::internal_server_error
  );
}
