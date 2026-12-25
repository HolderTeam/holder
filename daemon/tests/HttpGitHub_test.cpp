#include "TestCommand.h"
#include "api/Contract.h"
#include "capi/Context.h"
#include "github/GitHubSharing.h"
#include "http_test_helpers.h"
#include "platform/Paths.h"
#include "platform/ServerInfo.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace contract = holder::contract;
namespace github = holder::github;
namespace http = boost::beast::http;
using nlohmann::json;

namespace {

const std::string kKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";
const std::string kFingerprint = "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8";
const std::string kBase = "/repos/alice/notes";

struct MemorySecrets : holder::privacy::SecretStore {
  std::optional<std::string> secret; // the sign-in
  std::map<std::string, std::string> device_keys;

  static bool is_sign_in(const std::string& service) { return service == "holder.github"; }

  std::optional<holder::privacy::StoredSecret> get(
      const std::string& service,
      const std::string& account
  ) const override {
    if (is_sign_in(service)) {
      if (!secret) return std::nullopt;
      return holder::privacy::StoredSecret{{}, *secret};
    }
    const auto found = device_keys.find(account);
    if (found == device_keys.end()) return std::nullopt;
    return holder::privacy::StoredSecret{{}, found->second};
  }
  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }
  void set(
      const std::string& service,
      const std::string& account,
      const std::string& value,
      const std::string&,
      long long,
      long long
  ) override {
    if (is_sign_in(service)) {
      secret = value;
    } else {
      device_keys[account] = value;
    }
  }
  void remove(const std::string& service, const std::string& account) override {
    if (is_sign_in(service)) {
      secret.reset();
    } else {
      device_keys.erase(account);
    }
  }
};

// GitHub as Alice, the owner of alice/notes, sees it. Bob (2) can push; Carol (3) isn't on it.
struct FakeGitHub {
  std::mutex mutex;
  bool code_entered = false;
  bool online = true;
  bool limited = false;
  std::map<long long, std::string> accounts{{1, "alice"}, {2, "bob"}, {3, "carol"}};
  std::set<long long> members{1, 2};
  std::map<long long, std::string> invited;
  bool outsider = false; // whoever is signed in can't see the repository
  std::vector<json> my_invitations;
  json installations = json::array();
  std::map<std::string, bool> made; // repositories, and whether each is private
  std::string made_for;
  bool app_sees_made = true;
  std::map<long long, json> keys; // by ID
  std::map<int, json> issues;
  std::vector<std::string> sent;
  long long next_key = 10;

  void ask(int number, const std::string& device, const std::string& body = {}) {
    std::lock_guard lock(mutex);
    issues[number] = {
        {"number", number},
        {"user", {{"id", 2}, {"login", "bob"}}},
        {"state", "open"},
        {"labels", {{{"name", "holder:device-request"}}}},
        {"body",
         body.empty() ? contract::write_device_request_issue({kKey, device, "alice/notes"}).body
                      : body},
    };
  }

  github::HttpResponse sign_in(const std::string& path) {
    std::lock_guard lock(mutex);
    if (!online) throw github::TransportError("no connection");
    if (path.ends_with("/code"))
      return {
          200,
          R"({"device_code":"device","user_code":"WDJB-MJHT","expires_in":900,"interval":1,
              "verification_uri":"https://github.com/login/device"})",
          {},
          false
      };
    if (!code_entered) return {200, R"({"error":"authorization_pending"})", {}, false};
    return {200, R"({"access_token":"token"})", {}, false};
  }

  github::HttpResponse api(const github::HttpRequest& request) {
    std::lock_guard lock(mutex);
    if (!online) throw github::TransportError("no connection");
    if (limited) return {429, "", 900, false};
    const auto path = request.target.substr(0, request.target.find('?'));
    const auto name = request.method + " " + path;
    sent.push_back(name);
    const auto answer = [](int status, const json& body = json::object()) {
      return github::HttpResponse{status, body.dump(), {}, false};
    };
    const auto account = [&](long long id) {
      return json{{"id", id}, {"login", accounts.at(id)}};
    };
    if (name == "GET /user") return answer(200, account(1));
    if (name == "GET /user/installations") return answer(200, {{"installations", installations}});
    if (name == "POST /user/repos") {
      const auto asked = json::parse(request.body);
      const auto full_name = "alice/" + asked["name"].get<std::string>();
      if (made.contains(full_name))
        return answer(422, {{"errors", {{{"message", "name already exists on this account"}}}}});
      made[full_name] = asked["private"];
      made_for = asked["description"];
      return answer(201, {{"full_name", full_name}, {"private", made[full_name]}});
    }
    for (const auto& [full_name, is_private] : made)
      if (name == "GET /repos/" + full_name) {
        if (!app_sees_made) return answer(404);
        return answer(
            200,
            {{"full_name", full_name}, {"private", is_private}, {"permissions", {{"admin", true}}}}
        );
      }
    if (name == "GET /user/repository_invitations") return answer(200, my_invitations);
    if (name == "PATCH /user/repository_invitations/40") {
      outsider = false;
      my_invitations.clear();
      return answer(204);
    }
    if (outsider && name == "GET " + kBase) return answer(404);
    for (const auto& [id, login] : accounts) {
      if (name == "GET /user/" + std::to_string(id) || name == "GET /users/" + login)
        return answer(200, account(id));
      const auto at = kBase + "/collaborators/" + login;
      if (name == "GET " + at + "/permission")
        return answer(
            200,
            {{"permission",
              id == 1                ? "admin"
              : members.contains(id) ? "write"
                                     : "none"}}
        );
      if (name == "PUT " + at) {
        invited[500 + id] = login;
        return answer(201);
      }
      if (name == "DELETE " + at) return answer(members.erase(id) ? 204 : 404);
    }
    if (name == "GET " + kBase)
      return answer(
          200,
          {{"full_name", "alice/notes"},
           {"owner", account(1)},
           {"permissions", {{"admin", true}, {"push", true}}}}
      );
    json list = json::array();
    if (name == "GET " + kBase + "/collaborators") {
      for (const auto id : members)
        list.push_back(account(id));
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/invitations") {
      for (const auto& [id, login] : invited)
        list.push_back({{"id", id}, {"invitee", {{"id", 9}, {"login", login}}}});
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/keys") {
      for (const auto& [id, key] : keys)
        list.push_back(key);
      return answer(200, list);
    }
    if (name == "POST " + kBase + "/keys") {
      auto key = json::parse(request.body);
      for (const auto& [id, known] : keys)
        if (known["key"] == key["key"])
          return answer(
              422,
              {{"message", "Validation Failed"},
               {"errors", {{{"message", "key is already in use"}}}}}
          );
      key["id"] = next_key;
      return answer(201, keys[next_key++] = key);
    }
    if (name == "POST " + kBase + "/issues") {
      const auto filed = json::parse(request.body);
      issues[7] = {
          {"number", 7},
          {"user", account(1)},
          {"state", "open"},
          {"labels", {{{"name", filed["labels"][0]}}}},
          {"title", filed["title"]},
          {"body", filed["body"]},
      };
      return answer(201, issues[7]);
    }
    if (name == "GET " + kBase + "/issues") {
      for (const auto& [number, issue] : issues)
        list.push_back(issue);
      return answer(200, list);
    }
    const auto id_at = [&](const std::string& list_path) -> long long {
      const auto prefix = kBase + list_path;
      return path.starts_with(prefix) ? std::stoll(path.substr(prefix.size())) : 0;
    };
    if (const auto id = id_at("/keys/")) return answer(keys.erase(id) ? 204 : 404);
    if (const auto id = id_at("/invitations/")) return answer(invited.erase(id) ? 204 : 404);
    if (const auto number = static_cast<int>(id_at("/issues/")); issues.contains(number)) {
      if (request.method == "GET") return answer(200, issues.at(number));
      if (request.method == "PATCH") issues.erase(number);
      return answer(200);
    }
    return answer(name.ends_with("/comments") ? 201 : 404);
  }
};

bool has(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

struct CliResult {
  int code;
  std::string output;
  std::string error;
};

class Fixture {
 public:
  Fixture()
      : data_env("XDG_DATA_HOME", (dir / "data").string()),
        config_env("XDG_CONFIG_HOME", (dir / "config").string()),
        cache_env("XDG_CACHE_HOME", (dir / "cache").string()),
        keystore_env("HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string()),
        db(holder::test::open_db_with_schema(dir / "holder.db")),
        sign_in(secrets, sign_in_options()),
        settings(dir / "sharing.json"),
        requests(settings, monitor_options()),
        keys(secrets, dir / "keys.json"),
        sharing{sign_in, settings, requests, keys},
        server(
            "127.0.0.1",
            0,
            db,
            "token",
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            {},
            {},
            nullptr,
            &sharing
        ) {
    paths.ensure_dirs();
    for (const auto& [id, name, remote] :
         {std::tuple{
              "shared",
              "Shared",
              std::optional<std::string>("git@github.com:alice/notes.git")
          },
          std::tuple{"own", "Own", std::optional<std::string>("git@example.com:alice/own.git")}}) {
      std::filesystem::create_directories(dir / id);
      holder::git::GitRepo().open_or_init(dir / id);
      holder::test::create_project(db, id, (dir / id).string());
      holder::project::ProjectRepo projects(db);
      projects.update_name(id, name, 1);
      projects.update_git_remote(id, remote, 1);
    }
    bound = server.start();
    thread = std::make_unique<holder::test::HttpServerThreadGuard>(server, signals);
    REQUIRE(holder::test::wait_for_http_health_ready(bound.bind, bound.port, "token"));
    holder::core::ServerInfo info;
    info.pid = holder::core::current_pid();
    info.bind = bound.bind;
    info.port = bound.port;
    info.auth_token = "token";
    holder::core::write_server_info(paths.info_path(), info);
  }

  // Signed in as Alice, without going through the code.
  void signed_in(long long account_id = 1) {
    secrets.secret = json{
        {"account_id", account_id},
        {"login", "alice"},
        {"access_token", "token"},
        {"refresh_token", ""},
        {"expires_at", 0},
        {"rejected", false}
    }.dump();
  }

  json call(
      http::verb method,
      const std::string& target,
      const json& body = json::object(),
      http::status expected = http::status::ok
  ) {
    const auto answer = holder::test::http_json_request(
        bound.bind,
        bound.port,
        "token",
        method,
        target,
        body,
        expected
    );
    return answer.at(expected == http::status::ok ? "data" : "error");
  }
  json get(const std::string& target) { return call(http::verb::get, target); }
  std::string refusal(
      http::verb method,
      const std::string& target,
      http::status status,
      const json& body = json::object()
  ) {
    return call(method, target, body, status).at("code");
  }

  CliResult cli(const std::string& args) {
    const auto read = [](const std::filesystem::path& path) {
      std::ifstream in(path);
      std::ostringstream out;
      out << in.rdbuf();
      return out.str();
    };
    const auto out = dir / "cli.out";
    const auto err = dir / "cli.err";
    const int code = holder::test::run_system_command(
        std::string("\"") + HOLDER_CTL_PATH + "\" github " + args + " > \"" + out.string() +
        "\" 2> \"" + err.string() + "\""
    );
    return {code, read(out), read(err)};
  }

  std::vector<contract::ProjectDevice> devices() {
    holder::index::FtsIndexer fts(db);
    holder_context context(db, fts);
    return contract::list_project_devices(context, "shared");
  }

  const std::filesystem::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard data_env, config_env, cache_env, keystore_env;
  const holder::core::Paths paths = holder::core::Paths::resolve("holder");
  FakeGitHub fake;
  MemorySecrets secrets;
  holder::platform::Db db;
  github::GitHubSignIn sign_in;
  github::SharingSettings settings;
  github::DeviceRequestMonitor requests;
  github::DeviceKeys keys;
  github::GitHubSharing sharing;
  holder::api::HttpServer server;
  holder::api::HttpServer::BoundInfo bound;
  holder::core::SignalHandler signals;
  std::unique_ptr<holder::test::HttpServerThreadGuard> thread;

 private:
  github::SignInOptions sign_in_options() {
    github::SignInOptions options;
    options.client_id = "client";
    options.sign_in = [this](const std::string& path, const std::string&) {
      return fake.sign_in(path);
    };
    options.api = [this](const github::HttpRequest& request, const std::string&) {
      return fake.api(request);
    };
    options.wait = [](std::stop_token, std::chrono::seconds) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    };
    return options;
  }

  github::DeviceRequestMonitorOptions monitor_options() {
    github::DeviceRequestMonitorOptions options;
    options.client = [this] {
      return sign_in.client();
    };
    options.projects = [this] {
      holder::platform::Db own;
      own.open(dir / "holder.db");
      std::vector<github::SharedProject> shared;
      for (const auto& project : holder::project::ProjectRepo(own).list())
        shared.push_back({project.project_id, project.git_remote_url.value_or("")});
      return shared;
    };
    options.record = [this](
                         const std::string& project_id,
                         const contract::ProjectDevice& device,
                         std::optional<long long> replaced
                     ) {
      holder::platform::Db own;
      own.open(dir / "holder.db");
      holder::index::FtsIndexer fts(own);
      holder_context context(own, fts);
      (void)contract::record_project_device(context, project_id, device);
      if (replaced) contract::remove_project_device(context, project_id, *replaced);
    };
    options.records = [](const std::string&) {
      return github::DeviceRecords{};
    };
    return options;
  }
};

const std::string kRequests = "/projects/shared/github/device-requests/";

} // namespace

TEST_CASE("Signing in to GitHub over HTTP follows the code the person enters", "[github][http]") {
  Fixture f;
  CHECK(f.get("/github/account") == json{{"account", nullptr}, {"needs_sign_in", false}});

  const auto started = f.call(http::verb::post, "/github/sign-in");
  CHECK(started["status"] == "pending");
  CHECK(started["user_code"] == "WDJB-MJHT");
  CHECK(started["verification_url"] == "https://github.com/login/device");
  CHECK(started["message"].is_null());
  const auto attempt = "/github/sign-in/" + started["attempt_id"].get<std::string>();
  CHECK(f.get(attempt)["status"] == "pending");
  const auto cancelled = f.call(http::verb::delete_, attempt);
  CHECK(cancelled["status"] == "cancelled");
  CHECK(cancelled["user_code"].is_null());

  const auto again = f.call(http::verb::post, "/github/sign-in");
  CHECK(f.refusal(http::verb::get, attempt, http::status::not_found) == "not_found");
  {
    std::lock_guard lock(f.fake.mutex);
    f.fake.code_entered = true;
  }
  const auto now = "/github/sign-in/" + again["attempt_id"].get<std::string>();
  for (int i = 0; i < 400 && f.get(now)["status"] == "pending"; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  CHECK(f.get(now)["status"] == "connected");
  CHECK(f.get("/github/account")["account"] == json{{"account_id", 1}, {"login", "alice"}});
  CHECK(f.call(http::verb::delete_, "/github/account")["account"].is_null());
}

TEST_CASE("A project says how it can be shared over GitHub", "[github][http]") {
  Fixture f;
  const std::string project = "/projects/shared/github";
  SECTION("signed out, which asks GitHub nothing") {
    CHECK(
        f.get(project) ==
        json{{"repository", "alice/notes"}, {"access", nullptr}, {"automatic_approval", false}}
    );
    CHECK(f.fake.sent.empty());
  }
  SECTION("signed in") {
    f.signed_in();
    CHECK(f.get(project)["access"] == "admin");
    const json on{{"enabled", true}};
    CHECK(f.call(http::verb::put, project + "/automatic-approval", on) == on);
    CHECK(f.get(project)["automatic_approval"] == true);
  }
  SECTION("on another host") { CHECK(f.get("/projects/own/github")["repository"].is_null()); }
}

TEST_CASE("What the daemon can't do with GitHub is said", "[github][http]") {
  Fixture f;
  const std::string people = "/projects/shared/github/contributors";
  SECTION("signed out") {
    CHECK(f.refusal(http::verb::get, people, http::status::conflict) == "github_sign_in_required");
    CHECK(f.get("/github/device-requests")["problem"] == "github_sign_in_required");
  }
  SECTION("signed in") {
    f.signed_in();
    CHECK(
        f.refusal(http::verb::get, "/projects/own/github/contributors", http::status::conflict) ==
        "not_on_github"
    );
    CHECK(
        f.refusal(http::verb::get, "/projects/none/github", http::status::not_found) == "not_found"
    );
    CHECK(
        f.refusal(
            http::verb::delete_,
            "/projects/shared/github/devices/ten",
            http::status::bad_request
        ) == "invalid_argument"
    );
    {
      std::lock_guard lock(f.fake.mutex);
      f.fake.limited = true;
    }
    const auto limited =
        f.call(http::verb::get, people, json::object(), http::status::service_unavailable);
    CHECK(limited["code"] == "github_rate_limited");
    CHECK(limited["message"] == "GitHub is limiting requests. Try again in 15 minutes.");
    {
      std::lock_guard lock(f.fake.mutex);
      f.fake.online = false;
    }
    CHECK(
        f.refusal(http::verb::get, people, http::status::service_unavailable) == "github_offline"
    );
    CHECK(
        f.refusal(http::verb::post, "/github/sign-in", http::status::service_unavailable) ==
        "github_offline"
    );
  }
}

TEST_CASE("The owner adds or declines a device they were shown", "[github][http]") {
  Fixture f;
  f.signed_in();
  f.fake.ask(3, "Bob's phone");
  f.fake.ask(4, "", "Please add my laptop");
  CHECK(f.get("/github/device-requests")["checked_at"].is_null());

  const auto found = f.call(http::verb::post, "/github/device-requests/check");
  CHECK(found["problem"].is_null());
  CHECK(found["checked_at"].is_number());
  REQUIRE(found["pending"].size() == 2);
  const auto& phone = found["pending"][0];
  CHECK(phone["project_id"] == "shared");
  CHECK(phone["author"] == json{{"account_id", 2}, {"login", "bob"}});
  CHECK(phone["request"]["device_name"] == "Bob's phone");
  CHECK(phone["key_fingerprint"] == kFingerprint);
  CHECK(phone["has_access"] == false);
  CHECK(found["pending"][1]["request"].is_null());
  CHECK(f.get("/github/device-requests?project_id=own")["pending"].empty());

  SECTION("added, once it's still what they were shown") {
    auto shown = json{{"author_id", 2}, {"request", phone["request"]}};
    shown["request"]["device_name"] = "Another phone";
    const auto changed = f.call(http::verb::post, kRequests + "3/approve", shown);
    CHECK(changed["outcome"] == "not_added");
    CHECK(changed["decision"] == "changed");
    CHECK(f.fake.keys.empty());

    shown["request"] = phone["request"];
    const auto added = f.call(http::verb::post, kRequests + "3/approve", shown);
    CHECK(added["outcome"] == "added");
    CHECK(added["login"] == "bob");
    CHECK(added["message"].is_null());
    CHECK(f.fake.keys.at(10)["key"] == kKey);
    const auto devices = f.devices();
    REQUIRE(devices.size() == 1);
    CHECK(devices[0].deploy_key_id == 10);
    CHECK(devices[0].added_by == "alice");
    // It's gone from the list without waiting for the next check.
    const auto left = f.get("/github/device-requests")["pending"];
    REQUIRE(left.size() == 1);
    CHECK(left[0]["issue_number"] == 4);
  }
  SECTION("declined") {
    const json unread{{"request", nullptr}};
    CHECK(f.call(http::verb::post, kRequests + "4/decline", unread)["outcome"] == "declined");
    CHECK(f.get("/github/device-requests")["pending"].size() == 1);
  }
  SECTION("not declined while it can sync") {
    f.fake.keys[9] = {{"id", 9}, {"title", "by hand"}, {"key", kKey}};
    const json shown{{"request", phone["request"]}};
    CHECK(f.call(http::verb::post, kRequests + "3/decline", shown)["outcome"] == "has_access");
    CHECK(f.get("/github/device-requests")["pending"][0]["has_access"] == true);
  }
  SECTION("not shown to whoever signs in next") {
    f.sign_in.sign_out();
    const auto after = f.get("/github/device-requests");
    CHECK(after["pending"].empty());
    CHECK(after["checked_at"].is_null());
  }
}

TEST_CASE("People are invited and removed with their devices", "[github][http]") {
  Fixture f;
  f.signed_in();
  const std::string project = "/projects/shared/github";
  f.fake.ask(3, "Bob's phone");
  const auto phone =
      f.call(http::verb::post, "/github/device-requests/check")["pending"][0]["request"];
  f.call(http::verb::post, kRequests + "3/approve", {{"author_id", 2}, {"request", phone}});
  REQUIRE(f.devices().size() == 1);

  auto people = f.get(project + "/contributors");
  REQUIRE(people["members"].size() == 2);
  CHECK(people["members"][0] == json{{"account_id", 1}, {"login", "alice"}, {"owner", true}});
  CHECK(people["invitations"].empty());

  const auto invite = [&](const char* login) {
    return f.call(http::verb::post, project + "/invitations", {{"login", login}})["outcome"];
  };
  CHECK(invite("carol") == "invited");
  CHECK(invite("carol") == "already_invited");
  CHECK(invite("bob") == "already_contributor");
  people = f.get(project + "/contributors");
  REQUIRE(people["invitations"].size() == 1);
  const auto invitation = people["invitations"][0]["invitation_id"].get<long long>();
  CHECK(
      f.call(
          http::verb::delete_,
          project + "/invitations/" + std::to_string(invitation) + "?login=carol"
      )["outcome"] == "cancelled"
  );

  SECTION("all at once") {
    const auto removal = f.call(http::verb::delete_, project + "/contributors/2");
    CHECK(removal["outcome"] == "removed");
    CHECK(removal["devices"] == json::array({{{"deploy_key_id", 10}, {"outcome", "removed"}}}));
    CHECK(removal["records_unread"] == false);
    CHECK(removal["problem"].is_null());
    CHECK(f.fake.keys.empty());
    CHECK(f.devices().empty());
    CHECK(f.call(http::verb::delete_, project + "/contributors/1")["outcome"] == "is_owner");
  }
  SECTION("a device they left behind") {
    f.fake.members.erase(2); // on GitHub's own site
    const auto left = f.get(project + "/contributors")["devices_still_syncing"];
    REQUIRE(left.size() == 1);
    CHECK(left[0]["deploy_key_id"] == 10);
    CHECK(left[0]["login"] == "bob");
    const auto device = project + "/devices/10?only_if_left_over=true";
    f.fake.members.insert(2); // and back again
    CHECK(f.call(http::verb::delete_, device)["outcome"] == "kept");
    f.fake.members.erase(2);
    CHECK(f.call(http::verb::delete_, device)["outcome"] == "removed");
    CHECK(f.devices().empty());
  }
  SECTION("one device") {
    f.fake.keys[4] = {{"id", 4}, {"title", "deploy bot"}, {"key", kKey}};
    const auto listed = f.get(project + "/devices");
    CHECK(listed["records_unread"] == false);
    REQUIRE(listed["devices"].size() == 1); // not the key added by hand
    const auto device = listed["devices"][0];
    CHECK(device["deploy_key_id"] == 10);
    CHECK(device["title"] == f.fake.keys.at(10)["title"]);
    CHECK(device["key_fingerprint"] == kFingerprint);
    CHECK(device["login"] == "bob");
    CHECK(device["device_name"] == "Bob's phone");
    CHECK(device["added_at"].get<long long>() > 0);
    CHECK(f.call(http::verb::delete_, project + "/devices/10")["outcome"] == "removed");
    CHECK(f.fake.members.contains(2));
    CHECK(f.get(project + "/devices")["devices"].empty());
  }
}

TEST_CASE(
    "A contributor asks for this device to be added, and syncs with its own key",
    "[github][http]"
) {
  Fixture f;
  const std::string access = "/projects/shared/github/device-access";
  CHECK(
      f.get(access) ==
      json{{"status", "not_asked"}, {"issue_number", nullptr}, {"key_fingerprint", nullptr}}
  );
  SECTION("signed out") {
    CHECK(
        f.refusal(http::verb::post, access + "/request", http::status::conflict) ==
        "github_sign_in_required"
    );
    CHECK_FALSE(f.keys.public_key("alice/notes"));
  }
  SECTION("through GitHub") {
    f.signed_in();
    const auto asked = f.call(http::verb::post, access + "/request");
    CHECK(asked["status"] == "waiting");
    CHECK(asked["issue_number"] == 7);
    const auto key = f.keys.public_key("Alice/Notes");
    REQUIRE(key);
    const auto request = contract::read_device_request_text({f.fake.issues.at(7)["body"]}).request;
    REQUIRE(request);
    CHECK(request->public_key == *key);
    CHECK(request->repository == "alice/notes");

    f.fake.sent.clear();
    CHECK(f.call(http::verb::post, access + "/request") == asked); // the one that's open
    CHECK(std::ranges::find(f.fake.sent, "POST " + kBase + "/issues") == f.fake.sent.end());
    CHECK(f.get(access) == asked);
    f.fake.issues[7]["state"] = "closed";
    f.fake.issues[7]["state_reason"] = "not_planned";
    CHECK(f.get(access)["status"] == "declined");
    f.fake.issues[7]["state_reason"] = "completed";
    CHECK(f.get(access)["status"] == "added");
    // Once GitHub has let it in, that's known without the issue, which someone who lost their
    // access can't see.
    f.keys.set_accepted("alice/notes");
    f.fake.issues.clear();
    f.fake.sent.clear();
    CHECK(f.get(access)["status"] == "accepted");
    CHECK(f.fake.sent.empty());
    CHECK(f.call(http::verb::post, access + "/request")["status"] == "waiting");
  }
  SECTION("by hand, without signing in") {
    const auto message = f.call(http::verb::post, access + "/message");
    CHECK(message["file_name"].get<std::string>().ends_with(".holder"));
    const auto key = f.keys.public_key("alice/notes");
    REQUIRE(key);
    CHECK(has(message["text"], *key));
    holder::index::FtsIndexer fts(f.db);
    holder_context context(f.db, fts);
    const auto read = contract::read_holder_message(context, {message["message"]});
    REQUIRE(read.device_request);
    CHECK(read.device_request->public_key == *key);
    CHECK(read.project_name == "Shared");
    CHECK(f.fake.sent.empty());
  }
  SECTION("not over HTTPS, or on another host") {
    holder::project::ProjectRepo(f.db).update_git_remote(
        "shared",
        std::optional<std::string>("https://github.com/alice/notes.git"),
        2
    );
    CHECK(
        f.refusal(http::verb::post, access + "/message", http::status::conflict) ==
        "github_ssh_needed"
    );
    CHECK(
        f.refusal(
            http::verb::post,
            "/projects/own/github/device-access/request",
            http::status::conflict
        ) == "not_on_github"
    );
    CHECK_FALSE(f.keys.public_key("alice/notes"));
  }
}

TEST_CASE("A project gets a repository of its own on GitHub", "[github][http]") {
  Fixture f;
  f.signed_in();
  const std::string set_up = "/github/repository";
  // One that has a home already keeps it.
  CHECK(f.call(http::verb::post, "/projects/shared" + set_up).at("repository") == "alice/notes");
  CHECK(
      f.refusal(http::verb::post, "/projects/own" + set_up, http::status::conflict) ==
      "not_on_github"
  );

  std::filesystem::create_directories(f.dir / "new");
  holder::git::GitRepo().open_or_init(f.dir / "new");
  holder::test::create_project(f.db, "new", (f.dir / "new").string());
  holder::project::ProjectRepo projects(f.db);
  projects.update_name("new", "Mum's  Shopping!", 1);
  const auto result = [&] {
    return f.call(http::verb::post, "/projects/new" + set_up);
  };

  // An organization's installation isn't the person's own, nor is a suspended one any use.
  f.fake.installations = {
      {{"id", 5}, {"account", {{"id", 99}}}},
      {{"id", 6}, {"account", {{"id", 1}}}, {"suspended_at", "2026-01-01T00:00:00Z"}}
  };
  auto answer = result();
  CHECK(answer.at("outcome") == "app_needed");
  CHECK(answer.at("url") == "https://github.com/apps/holder-project-setup/installations/new");
  CHECK(f.fake.made.empty());
  {
    const holder::test::EnvGuard development("HOLDER_GITHUB_CLIENT_ID", "Iv23liFvueeHnGLLdbRz");
    CHECK(has(result().at("url").get<std::string>(), "holder-project-setup-development/"));
  }

  f.fake.installations = {{{"id", 7}, {"account", {{"id", 1}}}, {"suspended_at", nullptr}}};
  f.fake.app_sees_made = false;
  answer = result();
  CHECK(answer.at("outcome") == "app_needed");
  CHECK(answer.at("url") == "https://github.com/settings/installations/7");
  const std::string repository = "alice/holder-mum-s-shopping-new";
  CHECK(f.fake.made == std::map<std::string, bool>{{repository, true}});
  CHECK(f.fake.made_for == "Mum's  Shopping!");

  f.fake.app_sees_made = true;
  f.fake.made[repository] = false;
  CHECK(result().at("outcome") == "repository_public");
  CHECK_FALSE(projects.get("new")->git_remote_url);

  // The one made by the first attempt is used, rather than another.
  f.fake.made[repository] = true;
  answer = result();
  CHECK(answer.at("outcome") == "ready");
  CHECK(answer.at("repository") == repository);
  CHECK(f.fake.made.size() == 1);
  CHECK(projects.get("new")->git_remote_url == "git@github.com:" + repository + ".git");
  CHECK(projects.get("new")->git_provider == "github");
  CHECK(result().at("outcome") == "ready");
}

TEST_CASE("Someone joins a project they were invited to", "[github][http]") {
  const std::string join = "/projects/shared/github/join";
  {
    Fixture signed_out;
    CHECK(
        signed_out.refusal(http::verb::post, join, http::status::conflict, {{"file", nullptr}}) ==
        "github_sign_in_required"
    );
  }
  Fixture f;
  f.signed_in();
  CHECK(
      f.refusal(
          http::verb::post,
          "/projects/own/github/join",
          http::status::conflict,
          {{"file", nullptr}}
      ) == "not_on_github"
  );
  json file = nullptr;
  const auto outcome = [&] {
    return f.call(http::verb::post, join, {{"file", file}}).at("outcome").get<std::string>();
  };
  const auto invitation = [](int id, const std::string& repository, bool expired) {
    return json{{"id", id}, {"repository", {{"full_name", repository}}}, {"expired", expired}};
  };
  CHECK(outcome() == "already_in");
  f.fake.outsider = true;
  f.fake.my_invitations = {invitation(39, "carol/other", false)};
  CHECK(outcome() == "not_invited");
  f.fake.my_invitations = {invitation(38, "alice/notes", true)};
  CHECK(outcome() == "invitation_expired");
  f.fake.my_invitations = {
      invitation(39, "carol/other", false),
      invitation(38, "alice/notes", true),
      invitation(40, "Alice/Notes", false)
  };
  CHECK(outcome() == "joined");
  CHECK(outcome() == "already_in");
  // GitHub lists no invitations to an app, but the file says which it is.
  f.fake.outsider = true;
  const auto share = [&](const json& invitation_id) {
    return f
        .call(
            http::verb::post,
            "/projects/shared/github/share-file",
            {{"pin", ""}, {"invitation_id", invitation_id}}
        )
        .at("file");
  };
  file = share(nullptr);
  CHECK(outcome() == "not_invited");
  file = "not a file";
  CHECK(outcome() == "not_invited");
  file = share(41);
  CHECK(outcome() == "not_invited"); // cancelled since
  file = share(40);
  CHECK(outcome() == "joined");
  file = nullptr;
  // Cancelled while it was being accepted.
  f.fake.outsider = true;
  f.fake.my_invitations = {invitation(41, "alice/notes", false)};
  CHECK(outcome() == "not_invited");
}

TEST_CASE("The owner adds a device from a request that was sent by hand", "[github][http]") {
  Fixture f;
  f.signed_in();
  const std::string devices = "/projects/shared/github/devices";
  const auto text = [](const std::string& repository) {
    return contract::write_device_request_issue({kKey, "Bob's laptop", repository}).text;
  };
  const auto refused = [&](const json& body, http::status expected) {
    return f.refusal(http::verb::post, devices + "/read", expected, body);
  };
  CHECK(refused({{"text", "please add me"}}, http::status::bad_request) == "invalid_argument");
  CHECK(
      refused({{"text", "{\"format\":\"holder"}}, http::status::bad_request) == "invalid_argument"
  );
  CHECK(
      refused({{"text", text("bob/other")}}, http::status::conflict) == "github_other_repository"
  );

  const auto sent = f.call(http::verb::post, devices + "/read", {{"text", text("Alice/Notes")}});
  CHECK(sent["request"]["device_name"] == "Bob's laptop");
  CHECK(sent["key_fingerprint"] == kFingerprint);
  CHECK(f.devices().empty());
  json body{{"request", sent["request"]}, {"account_id", 4}};
  auto added = f.call(http::verb::post, devices, body);
  CHECK(added["outcome"] == "not_added"); // an account that can't push
  CHECK(added["decision"] == "not_allowed");
  CHECK(f.fake.keys.empty());

  // Without saying whose, then with: its key is given their name, so it goes when they do.
  body["account_id"] = nullptr;
  CHECK(f.call(http::verb::post, devices, body)["outcome"] == "added");
  REQUIRE(f.devices().size() == 1);
  CHECK_FALSE(f.devices()[0].host_user_id);
  body["account_id"] = 2;
  CHECK(f.call(http::verb::post, devices, body)["outcome"] == "added");
  REQUIRE(f.devices().size() == 1);
  CHECK(f.devices()[0].host_user_id == 2);
  CHECK_FALSE(f.devices()[0].request_number);
  CHECK(f.fake.keys.size() == 1);
  CHECK(f.call(http::verb::post, devices, body)["outcome"] == "added"); // again, to finish
  body["account_id"] = nullptr;
  CHECK(f.call(http::verb::post, devices, body)["outcome"] == "key_conflict");
  CHECK(
      f.call(http::verb::delete_, "/projects/shared/github/contributors/2")["outcome"] == "removed"
  );
  CHECK(f.fake.keys.empty());
}

TEST_CASE("holderctl shares a project over GitHub", "[github][http][cli]") {
  Fixture f;
  const std::string shared = " --project Shared";
  auto result = f.cli("status" + shared);
  CHECK(result.code == 0);
  CHECK(has(result.output, "Not signed in"));
  CHECK(has(result.output, "Repository: alice/notes"));
  CHECK(has(f.cli("status --project Own").output, "isn't on GitHub"));
  result = f.cli("people" + shared);
  CHECK(result.code == 1);
  CHECK(has(result.error, "Sign in to GitHub"));

  f.fake.code_entered = true;
  result = f.cli("login --no-browser");
  CHECK(result.code == 0);
  CHECK(has(result.error, "https://github.com/login/device"));
  CHECK(has(result.error, "WDJB-MJHT"));
  CHECK(result.output == "Signed in as alice.\n");
  CHECK(has(f.cli("status" + shared).output, "Your access: admin"));

  // A device's name is whatever its owner typed, so it isn't let near the terminal as it is.
  f.fake.ask(3, "Bob's \u009b31mphone");
  f.fake.ask(4, "", "Please add my laptop");
  CHECK(has(f.cli("requests" + shared).output, "Not checked yet"));
  result = f.cli("requests --check" + shared);
  CHECK(has(result.output, "3  Bob's ?31mphone, from bob\n    " + kFingerprint));
  CHECK(has(result.output, "4  unreadable"));
  CHECK(f.cli("approve 4" + shared).code == 1);
  CHECK(has(f.cli("approve 9" + shared).error, "No request 9"));
  result = f.cli("approve 3" + shared);
  CHECK(result.code == 0);
  CHECK(has(result.error, kFingerprint));
  CHECK(has(result.output, "It can sync now"));
  CHECK(f.devices().size() == 1);
  result = f.cli("devices" + shared);
  CHECK(result.output == "10  Bob's ?31mphone (bob)\n    " + kFingerprint + "\n");
  CHECK(f.cli("decline 4" + shared).output == "Declined.\n");
  CHECK(f.cli("requests" + shared).output == "No devices are waiting.\n");

  const auto file = f.dir / "request.txt";
  std::ofstream(file) << contract::write_device_request_issue({kKey, "Laptop", "alice/notes"}).text;
  CHECK(has(f.cli("add " + file.string() + " --for nobody" + shared).error, "isn't on this project")
  );
  CHECK(
      f.cli("add " + file.string() + " --for bob" + shared).output ==
      "Added Laptop. It can sync now.\n"
  );
  CHECK(has(f.cli("add missing" + shared).error, "Couldn't open"));

  CHECK(has(f.cli("invite carol" + shared).output, "Invited carol"));
  CHECK(f.cli("people" + shared).output == "alice  (owner)\nbob\ncarol  (invited)\n");
  CHECK(has(f.cli("uninvite Carol" + shared).output, "Cancelled"));
  CHECK(f.cli("uninvite carol" + shared).code == 1);
  CHECK(f.cli("invite nobody" + shared).code == 1);
  CHECK(has(f.cli("remove dave" + shared).error, "dave isn't on this project"));
  result = f.cli("remove Bob" + shared);
  CHECK(result.code == 0);
  CHECK(result.output == "Removed Bob.\n  Device 10: removed\n");
  CHECK(f.devices().empty());

  CHECK(f.cli("auto-approve on" + shared).code == 0);
  const auto status = json::parse(f.cli("status --json" + shared).output);
  CHECK(status["sharing"]["automatic_approval"] == true);

  CHECK(has(f.cli("join" + shared).output, "You can already work on this project."));
  f.fake.outsider = true;
  const auto not_invited = f.cli("join" + shared);
  CHECK(not_invited.code != 0);
  CHECK(has(not_invited.output + not_invited.error, "no invitation"));
  CHECK(f.cli("logout").output == "Signed out.\n");

  for (const auto* wrong :
       {"",
        "nothing",
        "approve",
        "invite a b",
        "login --project Shared",
        "auto-approve maybe",
        "people --check",
        "join --check"}) {
    CAPTURE(wrong);
    CHECK(f.cli(wrong).code == 2);
  }
  CHECK(has(f.cli("--help").output, "holderctl github login"));
}
