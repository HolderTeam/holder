#include "api/GeneratedRoutes.h"
#include "http_test_helpers.h"
#include "project/ProjectRepo.h"

using holder::test::ensure_uuid_seeded;
using holder::test::EnvGuard;
using holder::test::http_json_request;
using holder::test::make_temp_dir;
using holder::test::open_db_with_schema;

TEST_CASE("HTTP project recovery token export/import round-trip", "[http]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  ensure_uuid_seeded();

  const auto projects_root = dir / "projects_root";
  std::filesystem::create_directories(projects_root);
  EnvGuard root_env("HOLDER_PROJECTS_ROOT", projects_root.string());

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard server_thread(server, signals);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  const auto created = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects",
      {{"project_id", "proj-1"}, {"name", "Project One"}},
      boost::beast::http::status::created
  );
  REQUIRE(created["ok"] == true);

  const auto fetched = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/projects/proj-1",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  REQUIRE(fetched["data"]["project_key_id"].is_string());
  const std::string key_id = fetched["data"]["project_key_id"].get<std::string>();
  REQUIRE_FALSE(key_id.empty());

  const auto exported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/export",
      {{"pin", "velvet badger lantern"}},
      boost::beast::http::status::ok
  );
  REQUIRE(exported["ok"] == true);
  REQUIRE(exported["data"]["project_id"] == "proj-1");
  REQUIRE(exported["data"]["key_id"] == key_id);
  REQUIRE(exported["data"]["recovery_token"].is_string());
  const std::string recovery_token = exported["data"]["recovery_token"].get<std::string>();
  REQUIRE_FALSE(recovery_token.empty());

  // The API sets a project's privacy only when it is made, so the test changes it underneath.
  holder::project::ProjectRepo(db).update_privacy_mode("proj-1", "plain", 30);
  holder::project::ProjectRepo(db).update_project_key_id("proj-1", std::nullopt, 30);

  const auto fetched_cleared = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/projects/proj-1",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  REQUIRE(fetched_cleared["data"]["project_key_id"].is_null());

  const auto bad_import = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/import",
      {{"pin", "wrong"}, {"recovery_token", recovery_token}},
      boost::beast::http::status::bad_request
  );
  REQUIRE(bad_import["ok"] == false);
  REQUIRE(bad_import["error"]["code"] == "recovery_token_invalid");

  const auto imported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/import",
      {{"pin", "velvet badger lantern"}, {"recovery_token", recovery_token}},
      boost::beast::http::status::ok
  );
  REQUIRE(imported["ok"] == true);
  REQUIRE(imported["data"]["project_id"] == "proj-1");

  const auto fetched_after_import = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/projects/proj-1",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  REQUIRE(fetched_after_import["data"]["project_key_id"] == key_id);

  server_thread.stop();
}

TEST_CASE("HTTP recovery token import rejects project mismatch", "[http]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  ensure_uuid_seeded();

  const auto projects_root = dir / "projects_root";
  std::filesystem::create_directories(projects_root);
  EnvGuard root_env("HOLDER_PROJECTS_ROOT", projects_root.string());

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard server_thread(server, signals);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects",
      {{"project_id", "proj-1"}, {"name", "Project One"}},
      boost::beast::http::status::created
  );
  http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects",
      {{"project_id", "proj-2"}, {"name", "Project Two"}},
      boost::beast::http::status::created
  );

  const auto exported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/export",
      {{"pin", "velvet badger lantern"}},
      boost::beast::http::status::ok
  );
  const std::string recovery_token = exported["data"]["recovery_token"].get<std::string>();

  const auto mismatch = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-2/recovery-token/import",
      {{"pin", "velvet badger lantern"}, {"recovery_token", recovery_token}},
      boost::beast::http::status::bad_request
  );
  REQUIRE(mismatch["ok"] == false);

  server_thread.stop();
}

TEST_CASE(
    "HTTP global recovery token import retries after its local remote becomes available",
    "[http]"
) {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  ensure_uuid_seeded();

  const auto projects_root = dir / "projects_root";
  std::filesystem::create_directories(projects_root);
  EnvGuard root_env("HOLDER_PROJECTS_ROOT", projects_root.string());

  const auto remote = dir / "remote";
  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard server_thread(server, signals);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects",
      {{"project_id", "proj-1"}, {"name", "Project One"}, {"git_remote_url", remote.string()}},
      boost::beast::http::status::created
  );

  const auto source = holder::project::ProjectRepo(db).get("proj-1").value();
  const auto card = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/cards",
      {{"title", "Recovered card"}, {"content", "durable remote content"}},
      boost::beast::http::status::created
  );
  const auto card_id = card["data"]["card_id"].get<std::string>();
  const auto exported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/export",
      {{"pin", "velvet badger lantern"}},
      boost::beast::http::status::ok
  );
  const std::string recovery_token = exported["data"]["recovery_token"].get<std::string>();
  const std::string key_id = exported["data"]["key_id"].get<std::string>();

  http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::delete_,
      "/projects/proj-1",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );

  const auto imported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/recovery-token/import",
      {{"pin", "velvet badger lantern"}, {"recovery_token", recovery_token}},
      boost::beast::http::status::created
  );
  REQUIRE(imported["ok"] == true);
  REQUIRE(imported["data"]["project_id"] == "proj-1");
  REQUIRE(imported["data"]["project_created"] == true);
  REQUIRE(imported["data"]["remote_hint_present"] == true);
  REQUIRE(imported["data"]["remote_configured"] == true);
  REQUIRE(imported["data"]["remote_error"].is_null());
  REQUIRE(imported["data"]["pull_status"] == "failed");
  REQUIRE(imported["data"]["pull_error"].is_string());

  const auto fetched = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/projects/proj-1",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  REQUIRE(fetched["ok"] == true);
  REQUIRE(fetched["data"]["project_id"] == "proj-1");
  REQUIRE(fetched["data"]["project_key_id"] == key_id);
  REQUIRE(fetched["data"]["git_remote_url"] == remote.string());

  const auto recovered_root = fetched["data"]["root_path"].get<std::string>();
  REQUIRE_FALSE(
      std::filesystem::exists(std::filesystem::path(recovered_root) / ".holder/project.json")
  );
  std::filesystem::copy(source.root_path, remote, std::filesystem::copy_options::recursive);
  const auto pull = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/git/pull",
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  INFO(pull.dump());
  REQUIRE(pull["data"]["pull"]["status"] == "succeeded");
  REQUIRE(std::filesystem::is_regular_file(
      std::filesystem::path(recovered_root) / ".holder/project.json"
  ));
  const auto recovered = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/projects/proj-1/cards/" + card_id,
      nlohmann::json::object(),
      boost::beast::http::status::ok
  );
  REQUIRE(recovered["data"]["content"] == "durable remote content");

  server_thread.stop();
}

TEST_CASE("HTTP global recovery token import matches existing project_id", "[http]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  ensure_uuid_seeded();

  const auto projects_root = dir / "projects_root";
  std::filesystem::create_directories(projects_root);
  EnvGuard root_env("HOLDER_PROJECTS_ROOT", projects_root.string());

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard server_thread(server, signals);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects",
      {{"project_id", "proj-1"}, {"name", "Project One"}},
      boost::beast::http::status::created
  );

  const auto exported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/projects/proj-1/recovery-token/export",
      {{"pin", "velvet badger lantern"}},
      boost::beast::http::status::ok
  );
  const std::string recovery_token = exported["data"]["recovery_token"].get<std::string>();

  const auto imported = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::post,
      "/recovery-token/import",
      {{"pin", "velvet badger lantern"}, {"recovery_token", recovery_token}},
      boost::beast::http::status::ok
  );
  REQUIRE(imported["ok"] == true);
  REQUIRE(imported["data"]["project_id"] == "proj-1");
  REQUIRE(imported["data"]["project_created"] == false);
  REQUIRE(imported["data"]["remote_hint_present"] == false);
  REQUIRE(imported["data"]["remote_configured"] == false);
  REQUIRE(imported["data"]["remote_error"].is_null());
  REQUIRE(imported["data"]["pull_status"] == "not_attempted");
  REQUIRE(imported["data"]["pull_error"].is_null());

  server_thread.stop();
}

TEST_CASE("Recovery routes distinguish a missing project from missing key material", "[http]") {
  namespace http = boost::beast::http;
  const auto dir = make_temp_dir();
  EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (dir / "empty-keystore").string());
  auto db = open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "plain", (dir / "plain").string());
  holder::test::create_project(db, "locked", (dir / "locked").string());
  holder::project::ProjectRepo projects(db);
  projects.update_privacy_mode("locked", "encrypted_git", 2);
  projects.update_project_key_id("locked", "absent-test-key", 2);

  struct Case {
    const char* target;
    nlohmann::json body;
    http::status status;
    const char* code;
  };
  for (const auto& test : {
           Case{
               "/projects/missing/recovery-token/export",
               {{"pin", "velvet badger lantern"}},
               http::status::not_found,
               "not_found"
           },
           Case{
               "/projects/plain/recovery-token/export",
               {{"pin", "velvet badger lantern"}},
               http::status::bad_request,
               "invalid_argument"
           },
           Case{
               "/projects/locked/recovery-token/export",
               {{"pin", "velvet badger lantern"}},
               http::status::conflict,
               "key_missing"
           },
           Case{
               "/projects/missing/recovery-token/import",
               {{"pin", "velvet badger lantern"}, {"recovery_token", "unused"}},
               http::status::not_found,
               "not_found"
           },
       }) {
    CAPTURE(test.target);
    http::request<http::string_body> req{http::verb::post, test.target, 11};
    req.body() = test.body.dump();
    req.prepare_payload();
    http::response<http::string_body> res;
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    INFO(res.body());
    REQUIRE(res.result() == test.status);
    CHECK(nlohmann::json::parse(res.body()).at("error").at("code") == test.code);
  }
}
