#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/GeneratedRoutes.h"
#include "api/support/PrivacyErrors.h"
#include "card/CardRepo.h"
#include "card/LinkRepo.h"
#include "card/TagRepo.h"
#include "git/GitOps.h"
#include "http_test_helpers.h"
#include "model/Project.h"
#include "platform/Paths.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"

#include <boost/beast/http.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
namespace http = boost::beast::http;

http::request<http::string_body> make_request(
    http::verb method,
    const std::string& target,
    const nlohmann::json& body = nlohmann::json()
) {
  http::request<http::string_body> req{method, target, 11};
  req.set(http::field::host, "127.0.0.1");
  if (!body.is_null() && !body.empty()) {
    req.set(http::field::content_type, "application/json");
    req.body() = body.dump();
    req.prepare_payload();
  }
  return req;
}

class ProjectRoutesTestGitOps final : public holder::git::GitOps {
 public:
  holder::git::RemoteProbeResult probe_result{
      .status = holder::git::RemoteProbeStatus::Reachable,
      .remote_has_head = true,
      .error_message = {},
  };
  holder::git::PushResult push_result{
      .status = holder::git::PushStatus::Pushed,
      .ahead_count = 0,
      .behind_count = 0,
      .error_message = {},
  };
  bool throw_on_set_remote = false;
  bool throw_on_pull = false;
  std::vector<std::string> calls;

  void open_or_init(const std::filesystem::path& path) override {
    std::filesystem::create_directories(path);
  }
  void write_file(const std::filesystem::path&, const std::string&) override {}
  void stage_path(const std::filesystem::path&) override {}
  void remove_path(const std::filesystem::path&) override {}
  void commit(const std::string&) override {}
  void set_remote(const std::string&, const std::string&) override {
    calls.emplace_back("remote");
    if (throw_on_set_remote) {
      throw std::runtime_error("set_remote failed");
    }
  }
  void remove_remote(const std::string&) override {}
  void pull_remote_ff_only(const std::string&) override {
    calls.emplace_back("pull");
    if (throw_on_pull) {
      throw std::runtime_error("pull failed");
    }
  }
  holder::git::RemoteProbeResult probe_remote(const std::string&) override { return probe_result; }
  holder::git::RemoteProbeResult probe_remote_url(const std::string&) override {
    return probe_result;
  }
  holder::git::PushResult push_branch(const std::string&, const std::string&, bool) override {
    calls.emplace_back("push");
    return push_result;
  }
  std::filesystem::path repo_dir() const override { return {}; }
};

// Routes a request through the generated routes, as the daemon does.
bool route_project(
    const boost::beast::http::request<boost::beast::http::string_body>& req,
    boost::beast::http::response<boost::beast::http::string_body>& res,
    holder::platform::Db& db,
    holder::git::GitOps* git
) {
  return holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, nullptr, git, [] {
    return std::string("generated-id");
  });
}

} // namespace

TEST_CASE(
    "Generated project deletion records a removal without deleting files",
    "[project-routes]"
) {
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard data_env("XDG_DATA_HOME", (dir / "data").string());
  holder::test::EnvGuard config_env("XDG_CONFIG_HOME", (dir / "config").string());
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  const auto managed_root = dir / "projects";
  const auto project_root = managed_root / "to-delete";
  std::filesystem::create_directories(project_root / ".holder");
  std::ofstream(project_root / ".holder" / "project.json")
      << nlohmann::json{{"project_id", "proj-delete"}};

  holder::model::Project project;
  project.project_id = "proj-delete";
  project.name = "To delete";
  project.root_path = project_root.string();
  project.privacy_mode = "plain";
  project.created_at = 1;
  project.updated_at = 1;
  holder::project::ProjectRepo repo(db);
  repo.create(project);
  holder::project::ProjectSyncRepo sync_repo(db);
  sync_repo.record_push_result(project.project_id, "pushed", true, std::nullopt, 2);
  holder::core::ProjectRegistry registry(
      holder::core::Paths::resolve("holder").project_registry_path()
  );
  registry.remember({project});
  REQUIRE(registry.discover_roots(managed_root).size() == 1);

  auto req = make_request(http::verb::delete_, "/projects/proj-delete");
  http::response<http::string_body> res;
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::ok);
  // The project, as it was.
  const auto deleted = nlohmann::json::parse(res.body());
  REQUIRE(deleted["data"]["project_id"] == "proj-delete");
  REQUIRE(deleted["data"]["name"] == "To delete");
  REQUIRE_FALSE(repo.get(project.project_id).has_value());
  REQUIRE_FALSE(sync_repo.get(project.project_id).has_value());
  REQUIRE(std::filesystem::exists(project_root / ".holder" / "project.json"));
  REQUIRE(registry.discover_roots(managed_root).empty());
}

TEST_CASE("ProjectRoutes returns false when path does not match", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");

  auto req = make_request(http::verb::get, "/not-projects");
  http::response<http::string_body> res;

  const bool handled = route_project(req, res, db, nullptr);
  REQUIRE_FALSE(handled);
}

TEST_CASE("ProjectRoutes global recovery import validates required fields", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");

  auto req = make_request(http::verb::post, "/recovery-token/import", nlohmann::json::object());
  http::response<http::string_body> res;

  const bool handled = route_project(req, res, db, nullptr);
  REQUIRE(handled);
  REQUIRE(res.result() == http::status::bad_request);
  const auto payload = nlohmann::json::parse(res.body());
  REQUIRE(payload["ok"] == false);
  REQUIRE(payload["error"]["code"] == "invalid_argument");
}

TEST_CASE("ProjectRoutes leave an empty project id segment unrouted", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");

  auto req = make_request(http::verb::get, "/projects/");
  http::response<http::string_body> res;

  // An empty project ID matches no route, so the router answers 404.
  REQUIRE_FALSE(route_project(req, res, db, nullptr));
}

TEST_CASE("ProjectRoutes covers additional uncovered branches", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::project::ProjectRepo repo(db);

  holder::model::Project project;
  project.project_id = "proj-1";
  project.name = "Proj One";
  project.root_path = (dir / "repo1").string();
  project.privacy_mode = "plain";
  project.created_at = 1;
  project.updated_at = 1;
  repo.create(project);

  ProjectRoutesTestGitOps git;

  auto call = [&](http::verb method,
                  const std::string& path,
                  const nlohmann::json& body = nlohmann::json()) {
    auto req = make_request(method, path, body);
    http::response<http::string_body> res;
    const bool handled = route_project(req, res, db, &git);
    REQUIRE(handled);
    return std::make_pair(res.result(), nlohmann::json::parse(res.body()));
  };

  SECTION("global recovery import missing fields path") {
    auto [status, payload] = call(http::verb::post, "/recovery-token/import", {{"x", 1}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }

  SECTION("generated projects list returns an internal error with closed db") {
    db.close();
    auto req = make_request(http::verb::get, "/projects");
    http::response<http::string_body> res;
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::internal_server_error);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "internal_error");
  }
}

TEST_CASE("ProjectRoutes git and project route error/status branches", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::project::ProjectRepo repo(db);

  holder::model::Project project;
  project.project_id = "proj-1";
  project.name = "Proj One";
  project.root_path = (dir / "repo1").string();
  project.privacy_mode = "plain";
  project.created_at = 1;
  project.updated_at = 1;
  project.git_remote_url = std::string("git@example.com:test/repo.git");
  project.git_provider = std::string("github");
  std::filesystem::create_directories(project.root_path);
  repo.create(project);

  const auto uuid_v4 = []() {
    return std::string("generated-id");
  };
  ProjectRoutesTestGitOps git;

  auto call = [&](http::verb method,
                  const std::string& path,
                  const nlohmann::json& body = nlohmann::json()) {
    auto req = make_request(method, path, body);
    http::response<http::string_body> res;
    const bool handled = route_project(req, res, db, &git);
    REQUIRE(handled);
    return std::make_pair(res.result(), nlohmann::json::parse(res.body()));
  };

  SECTION("git test-remote refuses a null remote") {
    git.probe_result = {
        .status = holder::git::RemoteProbeStatus::AuthFailed,
        .remote_has_head = false,
        .error_message = "auth",
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/test-remote", {{"remote_url", nullptr}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }

  SECTION("git test-remote emits reachable status with no error") {
    git.probe_result = {
        .status = holder::git::RemoteProbeStatus::Reachable,
        .remote_has_head = true,
        .error_message = {},
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/test-remote", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "reachable");
    REQUIRE(payload["data"]["error_message"].is_null());
    REQUIRE(payload["data"]["remote_has_head"] == true);
  }

  SECTION("git test-remote bad json catch") {
    auto req = make_request(http::verb::post, "/projects/proj-1/git/test-remote");
    req.body() = "{";
    req.prepare_payload();
    http::response<http::string_body> res;
    const bool handled = holder::api::dispatch_generated_routes(
        req,
        res,
        db,
        nullptr,
        nullptr,
        nullptr,
        &git,
        uuid_v4
    );
    REQUIRE(handled);
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("git push emits push status name") {
    git.push_result = {
        .status = holder::git::PushStatus::AuthFailed,
        .ahead_count = 0,
        .behind_count = 0,
        .error_message = "auth failed",
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/push", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "failed");
    REQUIRE(payload["data"]["push"]["status"] == "auth_failed");
  }

  SECTION("git push refuses plaintext blobs in an encrypted project") {
    repo.update_privacy_mode(project.project_id, "encrypted_git", 2);
    std::filesystem::create_directories(std::filesystem::path(project.root_path) / "cards");
    std::ofstream(std::filesystem::path(project.root_path) / "cards" / "unsafe.md") << "plaintext";
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/push", nlohmann::json::object());
    // Plaintext where only ciphertext belongs: Holder refuses to push it.
    REQUIRE(status == http::status::internal_server_error);
    REQUIRE(payload["error"]["code"] == "data_corrupted");
    REQUIRE(
        payload["error"]["message"].get<std::string>().find("cards/unsafe.md") != std::string::npos
    );
    // Refused before any Git work.
    REQUIRE(git.calls.empty());
  }

  SECTION("git push serializes empty local_head_commit as null") {
    git.push_result = {
        .status = holder::git::PushStatus::Pushed,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = "",
        .error_message = {},
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/push", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["push"]["status"] == "pushed");
    REQUIRE(payload["data"]["push"]["local_head_commit"].is_null());
  }

  SECTION("git push serializes non-empty local_head_commit") {
    git.push_result = {
        .status = holder::git::PushStatus::Pushed,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = "abc123def456",
        .error_message = {},
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/push", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["push"]["status"] == "pushed");
    REQUIRE(payload["data"]["push"]["local_head_commit"] == "abc123def456");
  }

  SECTION("git push bad json catch") {
    auto req = make_request(http::verb::post, "/projects/proj-1/git/push");
    req.body() = "{";
    req.prepare_payload();
    http::response<http::string_body> res;
    const bool handled = holder::api::dispatch_generated_routes(
        req,
        res,
        db,
        nullptr,
        nullptr,
        nullptr,
        &git,
        uuid_v4
    );
    REQUIRE(handled);
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("git routes report a missing project") {
    for (const std::string action : {"test-remote", "push", "pull", "sync"}) {
      CAPTURE(action);
      auto [status, payload] = call(http::verb::post, "/projects/missing/git/" + action);
      REQUIRE(status == http::status::not_found);
      REQUIRE(payload["error"]["code"] == "not_found");
    }
  }

  SECTION("missing key material is an internal privacy failure") {
    const holder::privacy::PrivacyError missing(
        holder::privacy::PrivacyErrorCode::KeyMaterialMissing,
        "missing"
    );
    REQUIRE_THROWS_AS(
        holder::api::support::throw_privacy_failure(missing),
        holder::api::support::PrivacyBroken
    );
  }

  SECTION("forced pull returns structured success") {
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/pull", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "succeeded");
    REQUIRE(payload["data"]["pull"]["attempted"] == true);
    REQUIRE(payload["data"]["pull"]["status"] == "succeeded");
    REQUIRE(payload["data"]["push"]["attempted"] == false);
    REQUIRE(git.calls == std::vector<std::string>{"remote", "pull"});
  }

  SECTION("forced sync pulls before pushing") {
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/sync", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "succeeded");
    REQUIRE(payload["data"]["pull"]["status"] == "succeeded");
    REQUIRE(payload["data"]["push"]["attempted"] == true);
    REQUIRE(payload["data"]["push"]["status"] == "pushed");
    REQUIRE(git.calls == std::vector<std::string>{"remote", "pull", "remote", "push"});
  }

  SECTION("forced sync does not push after pull failure") {
    git.throw_on_pull = true;
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/sync", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "failed");
    REQUIRE(payload["data"]["pull"]["status"] == "failed");
    REQUIRE(payload["data"]["push"]["attempted"] == false);
    REQUIRE(git.calls == std::vector<std::string>{"remote", "pull"});
  }

  SECTION("forced sync reports push failure") {
    git.push_result = {
        .status = holder::git::PushStatus::AuthFailed,
        .ahead_count = 1,
        .behind_count = 0,
        .error_message = "push authentication failed",
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/sync", {{"branch", "main"}});
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["status"] == "failed");
    REQUIRE(payload["data"]["push"]["status"] == "auth_failed");
    REQUIRE(payload["data"]["push"]["error_message"] == "push authentication failed");
  }

  SECTION("forced sync rejects a missing project") {
    auto [status, payload] =
        call(http::verb::post, "/projects/missing/git/sync", nlohmann::json::object());
    REQUIRE(status == http::status::not_found);
    REQUIRE(payload["error"]["code"] == "not_found");
  }

  SECTION("forced sync rejects malformed input") {
    auto req = make_request(http::verb::post, "/projects/proj-1/git/sync");
    req.body() = "{";
    req.prepare_payload();
    http::response<http::string_body> res;
    const bool handled = holder::api::dispatch_generated_routes(
        req,
        res,
        db,
        nullptr,
        nullptr,
        nullptr,
        &git,
        uuid_v4
    );
    REQUIRE(handled);
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("sync-status storage failure is an internal error") {
    db.close();
    auto [status, payload] = call(http::verb::get, "/projects/proj-1/git/sync-status");
    REQUIRE(status == http::status::internal_server_error);
    REQUIRE(payload["ok"] == false);
  }

  SECTION("sync-status is served by the generated route") {
    auto req = make_request(http::verb::get, "/projects/proj-1/git/sync-status");
    http::response<http::string_body> res;
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::ok);
  }

  SECTION("sync-status returns default sync object when no row exists") {
    auto [status, payload] = call(http::verb::get, "/projects/proj-1/git/sync-status");
    REQUIRE(status == http::status::ok);
    const nlohmann::json expected = {
        {"ok", true},
        {"data",
         {{"project_id", "proj-1"},
          {"last_commit_at", nullptr},
          {"last_push_at", nullptr},
          {"last_pull_at", nullptr},
          {"uncommitted_changes_count", 0},
          {"unpushed_commits_count", 0},
          {"last_push_status", nullptr},
          {"last_pull_status", nullptr},
          {"last_sync_error", nullptr},
          {"last_sync_error_at", nullptr},
          {"retry_count", 0},
          {"next_retry_at", nullptr},
          {"pull_retry_count", 0},
          {"next_pull_retry_at", nullptr},
          {"updated_at", nullptr},
          {"last_pull_changes", nullptr}}}
    };
    REQUIRE(payload == expected);
  }

  SECTION("sync-status maps existing zero updated_at to null") {
    holder::project::ProjectSyncRepo sync_repo(db);
    (void)sync_repo;
    db.exec(
        "INSERT INTO project_sync_state(project_id,uncommitted_changes_count,unpushed_commits_count,"
        "retry_count,pull_retry_count,updated_at) VALUES('proj-1',0,0,0,0,0) "
        "ON CONFLICT(project_id) DO UPDATE SET updated_at=0;"
    );

    auto [status, payload] = call(http::verb::get, "/projects/proj-1/git/sync-status");
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["updated_at"].is_null());
  }

  SECTION("sync-status lists a preserved copy whose original is gone") {
    holder::model::Card copy;
    copy.card_id = "11111111-1111-4111-8111-111111111111";
    copy.project_id = "proj-1";
    copy.title = "Renamed copy";
    copy.rel_path = "copy.md";
    copy.created_at = copy.updated_at = 10;
    holder::card::CardRepo(db).create(copy);
    const std::string original_id = "22222222-2222-4222-8222-222222222222";
    holder::card::LinkRepo(db).upsert_links(
        "proj-1",
        copy.card_id,
        {{"proj-1",
          copy.card_id,
          original_id,
          "card",
          holder::model::kConflictCopyLinkKind,
          std::nullopt,
          10,
          std::nullopt}}
    );

    auto [status, payload] = call(http::verb::get, "/projects/proj-1/git/sync-status");
    REQUIRE(status == http::status::ok);
    const auto& entries = payload["data"]["conflict_copies"];
    REQUIRE(entries.size() == 1);
    CHECK(entries[0]["original_card_id"] == original_id);
    CHECK(entries[0]["original"].is_null());
    CHECK(entries[0]["copy_card"]["card_id"] == copy.card_id);
    CHECK(entries[0]["copy_card"]["title"] == "Renamed copy");
  }

  SECTION("git push best-effort metrics catch still returns payload") {
    // No repo exists at root_path; inspect_repo_sync_metrics will throw and be swallowed.
    git.push_result = {
        .status = holder::git::PushStatus::Pushed,
        .ahead_count = 0,
        .behind_count = 0,
        .error_message = {},
    };
    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/git/push", nlohmann::json::object());
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["ok"] == true);
    REQUIRE(payload["data"]["push"]["status"] == "pushed");
  }

  SECTION("generated project get returns an internal error with closed db") {
    db.close();
    auto req = make_request(http::verb::get, "/projects/proj-1");
    http::response<http::string_body> res;
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::internal_server_error);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "internal_error");
  }

  SECTION("project delete internal error catch with closed db") {
    db.close();
    auto [status, payload] = call(http::verb::delete_, "/projects/proj-1");
    REQUIRE(status == http::status::internal_server_error);
    REQUIRE(payload["error"]["code"] == "internal_error");
  }

  SECTION("project metadata update persists successfully") {
    auto [status, payload] = call(http::verb::patch, "/projects/proj-1", {{"name", "Renamed"}});
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["project_id"] == "proj-1");
    REQUIRE(payload["data"]["name"] == "Renamed");
    REQUIRE(holder::project::ProjectRepo(db).get("proj-1")->name == "Renamed");
  }

  SECTION("project update rejects a null name") {
    auto [status, payload] = call(http::verb::patch, "/projects/proj-1", {{"name", nullptr}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
    REQUIRE(holder::project::ProjectRepo(db).get("proj-1")->name == "Proj One");
  }

  SECTION("project update clears nullable remote and provider") {
    auto [status, payload] = call(
        http::verb::patch,
        "/projects/proj-1",
        {{"git_remote_url", nullptr}, {"git_provider", nullptr}}
    );
    REQUIRE(status == http::status::ok);
    REQUIRE(payload["data"]["git_remote_url"].is_null());
    const auto updated = holder::project::ProjectRepo(db).get("proj-1");
    REQUIRE_FALSE(updated->git_remote_url.has_value());
    REQUIRE_FALSE(updated->git_provider.has_value());
  }

  SECTION("project update does not persist a rejected remote") {
    git.throw_on_set_remote = true;
    auto [status, payload] = call(
        http::verb::patch,
        "/projects/proj-1",
        {{"git_remote_url", "https://example.com/new.git"}}
    );
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
    REQUIRE(git.calls == std::vector<std::string>{"remote"});
    REQUIRE(
        holder::project::ProjectRepo(db).get("proj-1")->git_remote_url == project.git_remote_url
    );
  }
}

TEST_CASE("The contract's route lists project tags with card counts", "[project-routes][tags]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "proj-1", (dir / "repo").string());
  db.exec(
      "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, updated_at) "
      "VALUES('card-1','proj-1','One','cards/one.md',1,1,1),"
      "('card-2','proj-1','Two','cards/two.md',2,2,2);"
  );
  holder::card::TagRepo tags(db);
  tags.set_tags_for_card("proj-1", "card-1", {"android", "sync"}, 1);
  tags.set_tags_for_card("proj-1", "card-2", {"sync"}, 2);

  auto req = make_request(http::verb::get, "/projects/proj-1/tags");
  http::response<http::string_body> res;
  const bool handled = holder::api::dispatch_generated_routes(req, res, db);

  REQUIRE(handled);
  REQUIRE(res.result() == http::status::ok);
  const auto payload = nlohmann::json::parse(res.body());
  const nlohmann::json expected = {
      {"ok", true},
      {"data",
       nlohmann::json::array({
           {{"tag", "sync"}, {"card_count", 2}},
           {{"tag", "android"}, {"card_count", 1}},
       })}
  };
  REQUIRE(payload == expected);

  req = make_request(http::verb::get, "/projects/missing/tags");
  REQUIRE_FALSE(holder::api::is_public_generated_route(req));
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::not_found);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "not_found");

  req = make_request(http::verb::get, "/projects/bad%XX/tags");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::bad_request);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "invalid_argument");

  req = make_request(http::verb::get, "/projects");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::ok);
  const auto listed = nlohmann::json::parse(res.body());
  REQUIRE(listed["data"].size() == 1);
  REQUIRE(listed["data"][0]["git_remote_url"].is_null());
  REQUIRE(listed["data"][0]["project_key_id"].is_null());
  REQUIRE_FALSE(listed["data"][0].contains("card_count"));
  REQUIRE_FALSE(listed["data"][0].contains("sync"));

  req = make_request(http::verb::get, "/projects/proj-1");
  REQUIRE_FALSE(holder::api::is_public_generated_route(req));
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::ok);
  const auto fetched = nlohmann::json::parse(res.body());
  // The listing adds when a card last changed; the rest is the project as fetched.
  auto listed_project = listed["data"][0];
  REQUIRE(listed_project.contains("last_card_change_at"));
  listed_project.erase("last_card_change_at");
  REQUIRE(fetched["data"] == listed_project);

  req = make_request(http::verb::get, "/projects/missing");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::not_found);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "not_found");

  req = make_request(http::verb::delete_, "/projects/missing");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::not_found);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "not_found");

  req = make_request(http::verb::patch, "/projects/missing", {{"name", "Renamed"}});
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::not_found);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "not_found");

  req = make_request(http::verb::post, "/projects/proj-1/recovery-token/export");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::bad_request);

  // Google's redirect to the browser carries no token.
  req = make_request(http::verb::get, "/locations/l-1/oauth/google-drive/callback");
  REQUIRE(holder::api::is_public_generated_route(req));

  db.close();
  req = make_request(http::verb::get, "/projects/proj-1/tags");
  REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
  REQUIRE(res.result() == http::status::internal_server_error);
  REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "internal_error");
}

TEST_CASE("ProjectRoutes recovery import and encryption-check branches", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard config_env("XDG_CONFIG_HOME", (dir / "config").string());
  holder::test::EnvGuard root_env("HOLDER_PROJECTS_ROOT", (dir / "recovered").string());
  auto db = holder::test::open_db_with_schema(dir / "holder.db");

  auto call = [&](http::verb method,
                  const std::string& path,
                  const nlohmann::json& body = nlohmann::json()) {
    auto req = make_request(method, path, body);
    http::response<http::string_body> res;
    const bool handled = route_project(req, res, db, nullptr);
    REQUIRE(handled);
    return std::make_pair(res.result(), nlohmann::json::parse(res.body()));
  };

  SECTION("global recovery import can mark pull succeeded with remote hint") {
    const auto repo_root = dir / "enc-repo";

    auto [create_status, create_payload] = call(
        http::verb::post,
        "/projects",
        {{"project_id", "proj-enc"},
         {"name", "Encrypted"},
         {"root_path", repo_root.string()},
         {"privacy_mode", "encrypted_git"},
         {"git_remote_url", repo_root.string()},
         {"created_at", 10},
         {"updated_at", 10}}
    );
    REQUIRE(create_status == http::status::created);
    REQUIRE(create_payload["ok"] == true);

    auto [export_status, export_payload] =
        call(http::verb::post, "/projects/proj-enc/recovery-token/export", {{"pin", "1234"}});
    REQUIRE(export_status == http::status::ok);
    const std::string token = export_payload["data"]["recovery_token"].get<std::string>();

    auto [del_status, del_payload] = call(http::verb::delete_, "/projects/proj-enc");
    REQUIRE(del_status == http::status::ok);
    REQUIRE(del_payload["ok"] == true);

    auto [import_status, import_payload] = call(
        http::verb::post,
        "/recovery-token/import",
        {{"pin", "1234"}, {"recovery_token", token}}
    );
    REQUIRE(import_status == http::status::created);
    REQUIRE(import_payload["ok"] == true);
    REQUIRE(import_payload["data"]["remote_hint_present"] == true);
    REQUIRE(import_payload["data"]["remote_configured"] == true);
    REQUIRE(import_payload["data"]["pull_status"] == "succeeded");
    const auto recovered = holder::project::ProjectRepo(db).get("proj-enc");
    REQUIRE(recovered.has_value());
    const auto root = std::filesystem::path(recovered->root_path);
    REQUIRE(root != repo_root);
    REQUIRE(holder::project::read_project_manifest(root).project_id == "proj-enc");
    REQUIRE_FALSE(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));
  }

  SECTION("encryption-check plain and encrypted branches plus storage failure") {
    holder::project::ProjectRepo repo(db);

    holder::model::Project plain;
    plain.project_id = "proj-plain";
    plain.name = "Plain";
    plain.root_path = (dir / "plain").string();
    plain.privacy_mode = "plain";
    plain.created_at = 1;
    plain.updated_at = 1;
    repo.create(plain);

    auto [plain_status, plain_payload] =
        call(http::verb::get, "/projects/proj-plain/encryption-check");
    REQUIRE(plain_status == http::status::ok);
    REQUIRE(plain_payload["data"]["check"]["checked_files"] == 0);
    REQUIRE(plain_payload["data"]["check"]["unsafe_files"] == 0);

    holder::model::Project enc;
    enc.project_id = "proj-encrypted";
    enc.name = "Encrypted";
    enc.root_path = (dir / "encrypted").string();
    enc.privacy_mode = "encrypted_git";
    enc.created_at = 2;
    enc.updated_at = 2;
    repo.create(enc);
    std::filesystem::create_directories(enc.root_path);

    auto [enc_status, enc_payload] =
        call(http::verb::get, "/projects/proj-encrypted/encryption-check");
    REQUIRE(enc_status == http::status::ok);
    REQUIRE(enc_payload["data"]["check"].contains("unsafe_files"));
    const bool unsafe_files_is_int =
        enc_payload["data"]["check"]["unsafe_files"].is_number_unsigned() ||
        enc_payload["data"]["check"]["unsafe_files"].is_number_integer();
    REQUIRE(unsafe_files_is_int);

    db.close();
    auto [err_status, err_payload] =
        call(http::verb::get, "/projects/proj-encrypted/encryption-check");
    REQUIRE(err_status == http::status::internal_server_error);
    REQUIRE(err_payload["ok"] == false);
  }
}

TEST_CASE("ProjectRoutes create and recovery required field branches", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  ProjectRoutesTestGitOps git;

  auto call = [&](http::verb method,
                  const std::string& path,
                  const nlohmann::json& body = nlohmann::json()) {
    auto req = make_request(method, path, body);
    http::response<http::string_body> res;
    const bool handled = route_project(req, res, db, &git);
    REQUIRE(handled);
    return std::make_pair(res.result(), nlohmann::json::parse(res.body()));
  };

  SECTION("projects post missing name") {
    auto [status, payload] = call(http::verb::post, "/projects", {{"x", 1}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }

  SECTION("projects post refuses a project_key_id: Holder makes the key") {
    auto [status, payload] = call(
        http::verb::post,
        "/projects",
        {{"project_id", "proj-2"},
         {"name", "Two"},
         {"root_path", (dir / "repo2").string()},
         {"project_key_id", "k1"},
         {"privacy_mode", "plain"}}
    );
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }

  SECTION("project recovery export missing pin") {
    holder::project::ProjectRepo repo(db);
    holder::model::Project project;
    project.project_id = "proj-1";
    project.name = "One";
    project.root_path = (dir / "repo1").string();
    project.privacy_mode = "plain";
    project.project_key_id = std::string("kid");
    project.created_at = 1;
    project.updated_at = 1;
    repo.create(project);

    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/recovery-token/export", {{"x", 1}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }

  SECTION("project recovery import missing fields") {
    holder::project::ProjectRepo repo(db);
    holder::model::Project project;
    project.project_id = "proj-1";
    project.name = "One";
    project.root_path = (dir / "repo1").string();
    project.privacy_mode = "plain";
    project.created_at = 1;
    project.updated_at = 1;
    repo.create(project);

    auto [status, payload] =
        call(http::verb::post, "/projects/proj-1/recovery-token/import", {{"pin", "1234"}});
    REQUIRE(status == http::status::bad_request);
    REQUIRE(payload["error"]["code"] == "invalid_argument");
  }
}

TEST_CASE("Privacy failures retain their category when translated for HTTP", "[projects][routes]") {
  using Code = holder::privacy::PrivacyErrorCode;
  using namespace holder::api::support;
  const auto check = []<typename Failure>(Code code) {
    CAPTURE(static_cast<int>(code));
    try {
      throw_privacy_failure(holder::privacy::PrivacyError(code, "privacy detail"));
    } catch (const Failure& failure) {
      CHECK(failure.code() == code);
      CHECK(std::string(failure.what()) == "privacy detail");
    }
  };
  check.operator()<KeyringUnavailable>(Code::KeyringUnavailable);
  check.operator()<PrivacyBroken>(Code::CryptMetadataMissing);
  check.operator()<PrivacyRejected>(Code::EnvelopeInvalid);
}

TEST_CASE(
    "Scheduled project sync validates intervals and skips projects without a remote",
    "[project-routes]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "local", (dir / "project").string());
  ProjectRoutesTestGitOps git;
  const auto call = [&](const std::string& path) {
    auto req = make_request(http::verb::post, path);
    http::response<http::string_body> res;
    REQUIRE(route_project(req, res, db, &git));
    return res;
  };

  for (const auto& [query, field] : {
           std::pair{"?push_interval_seconds=-1", "push_interval_seconds"},
           std::pair{"?pull_interval_seconds=2147483648", "pull_interval_seconds"},
       }) {
    const auto res = call(std::string("/projects/local/git/sync-if-due") + query);
    REQUIRE(res.result() == http::status::bad_request);
    const auto error = nlohmann::json::parse(res.body()).at("error");
    CHECK(error.at("code") == "invalid_argument");
    CHECK(error.at("message").get<std::string>().find(field) != std::string::npos);
  }

  const auto missing = call("/projects/missing/git/sync-if-due");
  REQUIRE(missing.result() == http::status::not_found);
  CHECK(nlohmann::json::parse(missing.body()).at("error").at("code") == "not_found");

  const auto skipped = call(
      "/projects/local/git/sync-if-due?push_interval_seconds=20&pull_interval_seconds=30"
  );
  REQUIRE(skipped.result() == http::status::ok);
  const auto data = nlohmann::json::parse(skipped.body()).at("data");
  CHECK(data.at("project_id") == "local");
  CHECK(data.at("remote_url").is_null());
  CHECK(data.at("pull").at("attempted") == false);
  CHECK(data.at("push").at("attempted") == false);
  CHECK(git.calls.empty());
}

TEST_CASE("Project history routes page card activity and validate filters", "[project-routes]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "project", (dir / "project").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore cards(db, &fts);
  holder::test::create_card_fixture(cards, "first-card", "project", "First", "first", 10);
  holder::test::create_card_fixture(cards, "second-card", "project", "Second", "second", 11);

  const auto get = [&](const std::string& query) {
    CAPTURE(query);
    auto req = make_request(http::verb::get, "/projects/project/history" + query);
    http::response<http::string_body> res;
    REQUIRE(route_project(req, res, db, nullptr));
    return res;
  };

  const auto first = get("?kind=card&limit=1");
  REQUIRE(first.result() == http::status::ok);
  const auto page = nlohmann::json::parse(first.body()).at("data");
  REQUIRE(page.at("activities").size() == 1);
  REQUIRE(page.at("next_cursor").is_string());
  const auto next = get("?kind=card&limit=1&cursor=" + page.at("next_cursor").get<std::string>());
  REQUIRE(next.result() == http::status::ok);
  const auto next_page = nlohmann::json::parse(next.body()).at("data");
  REQUIRE(next_page.at("activities").size() == 1);
  CHECK(page.at("activities").front().at("oid") != next_page.at("activities").front().at("oid"));

  for (const std::string kind :
       {"resource", "location", "ai_data", "project_settings", "unknown"}) {
    CAPTURE(kind);
    const auto filtered = get("?kind=" + kind);
    REQUIRE(filtered.result() == http::status::ok);
    const auto activities = nlohmann::json::parse(filtered.body()).at("data").at("activities");
    for (const auto& activity : activities) {
      bool matches_filter = false;
      for (const auto& affected : activity.at("affected_objects"))
        matches_filter |= affected.at("kind") == kind;
      CHECK(matches_filter);
    }
  }

  for (const std::string query : {"?kind=invalid", "?cursor=short", "?limit=201"}) {
    CAPTURE(query);
    const auto res = get(query);
    REQUIRE(res.result() == http::status::bad_request);
    CHECK(nlohmann::json::parse(res.body()).at("error").at("code") == "invalid_argument");
  }
}
