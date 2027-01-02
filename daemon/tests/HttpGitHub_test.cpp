#include "TestCommand.h"
#include "api/Contract.h"
#include "capi/Context.h"
#include "git/CommitAuthor.h"
#include "github/GitHubSharing.h"
#include "home/Home.h"
#include "http_test_helpers.h"
#include "identity/Uuid.h"
#include "platform/Paths.h"
#include "platform/ServerInfo.h"
#include "privacy/CryptoService.h"
#include "privacy/ProjectPrivacy.h"

#include <git2.h>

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
  std::optional<std::string> secret;

  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string&)
      const override {
    if (!secret) return std::nullopt;
    return holder::privacy::StoredSecret{{}, *secret};
  }
  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }
  void set(
      const std::string&,
      const std::string&,
      const std::string& value,
      const std::string&,
      long long,
      long long
  ) override {
    secret = value;
  }
  void remove(const std::string&, const std::string&) override { secret.reset(); }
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
  bool opens_other = false; // accepting an invitation lets them into another repository
  std::vector<json> my_invitations;
  json installations = json::array();
  std::map<std::string, bool> made; // repositories, and whether each is private
  std::string made_for;
  bool app_sees_made = true;
  std::map<long long, json> keys; // by ID
  std::vector<std::string> sent;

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
      if (!opens_other) outsider = false;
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
      for (const auto id : members) {
        auto entry = account(id);
        if (id == 1) entry["permissions"] = {{"push", true}};
        list.push_back(std::move(entry));
      }
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/invitations") {
      for (const auto& [id, login] : invited)
        list.push_back({{"id", id}, {"invitee", {{"id", id - 500}, {"login", login}}}});
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/keys") {
      for (const auto& [id, key] : keys)
        list.push_back(key);
      return answer(200, list);
    }
    const auto id_at = [&](const std::string& list_path) -> long long {
      const auto prefix = kBase + list_path;
      return path.starts_with(prefix) ? std::stoll(path.substr(prefix.size())) : 0;
    };
    if (const auto id = id_at("/keys/")) return answer(keys.erase(id) ? 204 : 404);
    if (const auto id = id_at("/invitations/")) return answer(invited.erase(id) ? 204 : 404);
    return answer(404);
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

// Without the Git settings of whoever runs the tests, which would change who saves are by.
class NoGitSettings {
 public:
  explicit NoGitSettings(const std::filesystem::path& nowhere) {
    git_libgit2_init(); // Which would forget the path if it came later.
    set(nowhere.string().c_str());
  }
  ~NoGitSettings() {
    set(nullptr);
    git_libgit2_shutdown();
  }
  NoGitSettings(const NoGitSettings&) = delete;
  NoGitSettings& operator=(const NoGitSettings&) = delete;

 private:
  static void set(const char* path) {
    for (const auto level :
         {GIT_CONFIG_LEVEL_GLOBAL, GIT_CONFIG_LEVEL_XDG, GIT_CONFIG_LEVEL_SYSTEM})
      git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, level, path);
  }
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
        sharing{sign_in},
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

  CliResult cli(const std::string& args) { return command("github " + args); }

  CliResult command(const std::string& args) {
    const auto read = [](const std::filesystem::path& path) {
      std::ifstream in(path);
      std::ostringstream out;
      out << in.rdbuf();
      return out.str();
    };
    const auto out = dir / "cli.out";
    const auto err = dir / "cli.err";
    const int code = holder::test::run_system_command(
        std::string("\"") + HOLDER_CTL_PATH + "\" " + args + " > \"" + out.string() + "\" 2> \"" +
        err.string() + "\""
    );
    return {code, read(out), read(err)};
  }

  // Bob's phone, with a key of its own as Holder on Android gives it.
  void add_device() {
    {
      std::lock_guard lock(fake.mutex);
      fake.keys[10] = {
          {"id", 10},
          {"title", "Holder — alice/notes — Bob's phone (bob, #2)"},
          {"key", kKey}
      };
    }
    holder::index::FtsIndexer fts(db);
    holder_context context(db, fts);
    contract::ProjectDevice device;
    device.deploy_key_id = 10;
    device.key_fingerprint = kFingerprint;
    device.repository = "alice/notes";
    device.host_user_id = 2;
    device.host_login = "bob";
    device.device_name = "Bob's phone";
    device.added_at = 5;
    (void)contract::record_project_device(context, "shared", device);
  }

  std::vector<contract::ProjectDevice> devices() {
    holder::index::FtsIndexer fts(db);
    holder_context context(db, fts);
    return contract::list_project_devices(context, "shared");
  }

  const std::filesystem::path dir = holder::test::make_temp_dir();
  const NoGitSettings no_git_settings{dir / "none"};
  holder::test::EnvGuard data_env, config_env, cache_env, keystore_env;
  const holder::core::Paths paths = holder::core::Paths::resolve("holder");
  FakeGitHub fake;
  MemorySecrets secrets;
  holder::platform::Db db;
  github::GitHubSignIn sign_in;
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
};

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
    CHECK(f.get(project) == json{{"repository", "alice/notes"}, {"access", nullptr}});
    CHECK(f.fake.sent.empty());
  }
  SECTION("signed in") {
    f.signed_in();
    CHECK(f.get(project)["access"] == "admin");
  }
  SECTION("on another host") { CHECK(f.get("/projects/own/github")["repository"].is_null()); }
}

TEST_CASE("What the daemon can't do with GitHub is said", "[github][http]") {
  Fixture f;
  const std::string people = "/projects/shared/github/contributors";
  SECTION("signed out") {
    CHECK(f.refusal(http::verb::get, people, http::status::conflict) == "github_sign_in_required");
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
        f.refusal(http::verb::delete_, people + "/ten", http::status::bad_request) ==
        "invalid_argument"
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

TEST_CASE("Home isn't shared over GitHub", "[github][http][home]") {
  Fixture f;
  f.signed_in();
  holder::project::ProjectRepo projects(f.db);
  holder::git::RealGitOps git;
  auto project = projects.get("shared").value();
  holder::privacy::ensure_encrypted_project_ready(
      git,
      projects,
      project.project_id,
      project.root_path,
      project.project_key_id,
      project.updated_at,
      holder::identity::uuid_v4
  );
  projects.update_privacy_mode(project.project_id, "encrypted_git", project.updated_at);
  project = projects.get("shared").value();
  holder::home::make_home(git, project);
  // As on another device it was synced to, which has only the mark.
  std::filesystem::remove(
      std::filesystem::path(project.root_path) / holder::home::kThisDevicesHomePath
  );
  const std::string github = "/projects/shared/github";
  for (const auto& [path, body] :
       {std::pair{github + "/invitations", json{{"login", "carol"}}},
        std::pair{
            github + "/share-file",
            json{{"pin", "velvet badger lantern"}, {"invitation_id", nullptr}}
        }}) {
    const auto refused = f.call(http::verb::post, path, body, http::status::conflict);
    CHECK(refused["code"] == "home_is_private");
    CHECK(refused["message"] == std::string(contract::HOME_IS_PRIVATE));
  }
  CHECK(f.get(github + "/contributors")["invitations"].empty());
  CHECK(f.get("/projects/shared")["can_be_shared"] == false);
}

TEST_CASE(
    "Removing a contributor leaves their earlier work attributed",
    "[github][http][history]"
) {
  Fixture f;
  f.signed_in();
  const std::string project = "/projects/shared";
  const auto bob = [&] {
    holder::git::CommitAuthorScope author([](const std::string&) {
      return holder::git::CommitAuthor{"Bob", "2+bob@users.noreply.github.com"};
    });
    return f.call(http::verb::post, project + "/identities");
  }();
  const auto original = f.get(project + "/history").at("activities").at(0);
  const auto& author = original.at("author");
  REQUIRE(author.at("email") == "2+bob@users.noreply.github.com");
  f.call(
      http::verb::post,
      project + "/git-authors/claims",
      {{"identity_id", bob.at("identity_id")},
       {"name", author.at("name")},
       {"email", author.at("email")}}
  );
  const auto check_credit = [&] {
    const auto page = f.get(project + "/history");
    const auto& rows = page.at("activities");
    const auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& row) {
      return row.at("oid") == original.at("oid");
    });
    REQUIRE(found != rows.end());
    CHECK(found->at("author").at("attribution").at("identity_id") == bob.at("identity_id"));
  };
  f.add_device();
  check_credit();
  const auto removal = f.call(http::verb::delete_, project + "/github/contributors/2");
  REQUIRE(removal.at("outcome") == "removed");
  REQUIRE(f.devices().empty());
  check_credit();
}

TEST_CASE("People are invited and removed with their devices", "[github][http]") {
  Fixture f;
  f.signed_in();
  const std::string project = "/projects/shared/github";
  f.add_device();
  REQUIRE(f.devices().size() == 1);

  auto people = f.get(project + "/contributors");
  REQUIRE(people["members"].size() == 2);
  CHECK(people["repository"] == "alice/notes");
  CHECK(
      people["members"][0] ==
      json{{"account_id", 1}, {"login", "alice"}, {"owner", true}, {"can_push", true}}
  );
  CHECK(people["members"][1]["can_push"].is_null());
  REQUIRE(people["devices"].size() == 1);
  CHECK(people["devices"][0]["account_id"] == 2);
  CHECK(people["devices"][0]["deploy_key_id"] == 10);
  CHECK(people["devices_still_syncing"].empty());
  CHECK(people["invitations"].empty());

  const auto invite = [&](const char* login) {
    return f.call(http::verb::post, project + "/invitations", {{"login", login}})["outcome"];
  };
  CHECK(invite("carol") == "invited");
  CHECK(invite("carol") == "already_invited");
  CHECK(invite("bob") == "already_contributor");
  people = f.get(project + "/contributors");
  REQUIRE(people["invitations"].size() == 1);
  CHECK(people["invitations"][0]["account_id"] == 3);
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
    const auto removal = f.call(http::verb::delete_, project + "/contributors/2");
    CHECK(removal["devices"][0]["outcome"] == "removed");
    CHECK(f.get(project + "/contributors")["devices_still_syncing"].empty());
    CHECK(f.devices().empty());
  }
  SECTION("only the project still lists their device") {
    CHECK(f.get(project + "/contributors")["still_listed"].empty());
    f.fake.members.erase(2);
    f.fake.keys.clear();
    people = f.get(project + "/contributors");
    CHECK(people["devices_still_syncing"].empty());
    CHECK(people["still_listed"] == json::array({{{"account_id", 2}, {"login", "bob"}}}));
    CHECK(f.cli("remove bob --project Shared").code == 0);
    CHECK(f.devices().empty());
    CHECK(f.get(project + "/contributors")["still_listed"].empty());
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
  const auto told = [&](const std::string& what) {
    const auto said = f.cli("setup --project new");
    CHECK(said.code != 0);
    CHECK(has(said.error, what));
  };
  told("Allow Holder to use your GitHub account");
  {
    const holder::test::EnvGuard development("HOLDER_GITHUB_CLIENT_ID", "Iv23liFvueeHnGLLdbRz");
    CHECK(has(result().at("url").get<std::string>(), "holder-project-setup-development/"));
  }

  // The app asks for more than they allowed when they installed it, so nothing could be put there.
  const auto allowing = [&](const json& permissions) {
    f.fake.installations = {
        {{"id", 7},
         {"account", {{"id", 1}}},
         {"suspended_at", nullptr},
         {"permissions", permissions}}
    };
  };
  for (const auto& old :
       {json{{"administration", "write"}, {"metadata", "read"}},
        json{{"administration", "write"}, {"contents", "read"}},
        json{{"contents", "write"}}}) {
    allowing(old);
    answer = result();
    CHECK(answer.at("outcome") == "permissions_needed");
    CHECK(answer.at("url") == "https://github.com/settings/installations/7");
    CHECK(f.fake.made.empty());
  }
  told("Review and accept it, then run this again: https://github.com/settings/installations/7");

  allowing({{"administration", "write"}, {"contents", "write"}});
  f.fake.app_sees_made = false;
  answer = result();
  CHECK(answer.at("outcome") == "app_needed");
  CHECK(answer.at("url") == "https://github.com/settings/installations/7");
  const std::string repository = "alice/holder-mum-s-shopping-new";
  CHECK(f.fake.made == std::map<std::string, bool>{{repository, true}});
  CHECK(f.fake.made_for == "Mum's  Shopping!");
  told("Allow Holder to use " + repository);

  f.fake.app_sees_made = true;
  f.fake.made[repository] = false;
  CHECK(result().at("outcome") == "repository_public");
  told(repository + " is public");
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
  // One that came with another project's file says nothing about this one.
  f.fake.outsider = true;
  f.fake.opens_other = true;
  CHECK(outcome() == "not_invited");
  f.fake.opens_other = false;
  file = nullptr;
  // Cancelled while it was being accepted.
  f.fake.outsider = true;
  f.fake.my_invitations = {invitation(41, "alice/notes", false)};
  CHECK(outcome() == "not_invited");
}

TEST_CASE("An encrypted project's file still opens with an invitation in it", "[github][http]") {
  Fixture f;
  holder::project::ProjectRepo projects(f.db);
  holder::privacy::import_project_key(
      "shared",
      "key",
      holder::privacy::key_to_base64(holder::privacy::generate_random_key())
  );
  projects.update_privacy_mode("shared", "encrypted_git", 1);
  projects.update_project_key_id("shared", "key", 1);
  const auto file = f.call(
                         http::verb::post,
                         "/projects/shared/github/share-file",
                         {{"pin", "velvet badger lantern"}, {"invitation_id", 40}}
  )
                        .at("file")
                        .get<std::string>();
  CHECK(has(file, "github_invitation_id"));
  const auto opened = f.call(
      http::verb::post,
      "/projects/shared/recovery-token/import",
      {{"pin", "Velvet Badger Lantern"}, {"recovery_token", file}}
  );
  CHECK(opened.at("project_id") == "shared");
}

TEST_CASE(
    "holderctl keeps project credit independent of GitHub access",
    "[github][http][cli][history]"
) {
  Fixture f;
  f.signed_in();
  REQUIRE(f.command("use shared").code == 0);
  const std::string base = "/projects/shared";
  const auto save = [&](std::string name, std::string email) {
    holder::git::CommitAuthorScope author([&](const std::string&) {
      return holder::git::CommitAuthor{name, email};
    });
    return f.call(http::verb::post, base + "/identities").at("identity_id").get<std::string>();
  };
  const auto bob = save("B. Jones", "2+bob@users.noreply.github.com");
  const auto carol = save("bob", "work@example.org");
  const auto unrelated = save("bob", "independent@example.org");
  const auto credit = [&](const std::string& name, const std::string& email) {
    f.call(
        http::verb::post,
        base + "/git-authors/claims",
        {{"identity_id", bob}, {"name", name}, {"email", email}}
    );
  };
  credit("B. Jones", "2+bob@users.noreply.github.com");
  credit("bob", "work@example.org");

  const auto associate = [&](const std::string& person,
                             const std::string& host,
                             const std::string& type,
                             const std::string& identifier,
                             const std::string& service = "github") {
    return f.call(
        http::verb::post,
        base + "/claims",
        {{"subject", {{"object_type", "identity"}, {"object_id", person}}},
         {"property", "account"},
         {"value",
          {{"kind", "account"},
           {"service", service},
           {"host", host},
           {"identifier_type", type},
           {"identifier", identifier}}}}
    );
  };
  const auto report = [&](const std::string& options) {
    const auto result = f.command("contributors access " + options + " --json");
    INFO(result.error);
    REQUIRE(result.code == 0);
    return json::parse(result.output).at("data");
  };
  const auto for_person = [&](const std::string& person) {
    const auto view = report("--person " + person);
    REQUIRE(view.at("items").size() == 1);
    CHECK(view.at("access").at("unlinked").empty());
    return view.at("items").at(0);
  };
  // No account is established by the same login, even in a GitHub noreply address.
  associate(bob, "github.com", "login", "bob");
  associate(bob, "elsewhere.example.org", "id", "2");
  associate(bob, "github.com", "id", "2", "gitlab");
  CHECK(for_person(bob).at("access").empty());
  CHECK(for_person(unrelated).at("commit_count") == 0);
  associate(bob, "github.com", "id", "2");
  associate(carol, "github.com", "id", "3");
  f.add_device();
  f.call(http::verb::post, base + "/github/invitations", {{"login", "carol"}});
  const auto invited = for_person(carol);
  CHECK(invited.at("commit_count") == 0);
  REQUIRE(invited.at("access").size() == 1);
  CHECK(invited.at("access")[0].at("kind") == "invitation");
  CHECK(invited.at("access")[0].at("invitation_id") == 503);
  f.fake.invited.clear();
  f.fake.members.insert(3);
  const auto joined = for_person(carol);
  CHECK(joined.at("access").at(0).at("kind") == "member");
  CHECK(joined.at("commit_count") == 0);

  f.fake.sent.clear();
  const auto all = report("");
  CHECK(std::ranges::all_of(f.fake.sent, [](const auto& request) {
    return request.starts_with("GET ");
  }));
  CHECK(all.at("access").at("repository") == "alice/notes");
  CHECK(all.at("access").at("checked_at").is_number());
  CHECK(all.at("access").at("unlinked").at(0).at("login") == "alice");
  CHECK(std::ranges::any_of(all.at("items"), [](const auto& item) {
    return item.at("state") == "unknown" &&
           item.at("authors")[0].at("email") == "independent@example.org";
  }));
  const auto before = for_person(bob);
  CHECK(before.at("commit_count") == 2);
  CHECK(before.at("authors").size() == 2);
  CHECK(before.at("git_author_claims").size() == 2);
  REQUIRE(before.at("access").size() == 2);
  CHECK(before.at("access")[0].at("kind") == "member");
  CHECK(before.at("access")[1].at("device_name") == "Bob's phone");
  const auto text = f.command("contributors access --person " + bob).output;
  CHECK(has(text, "holderctl history --person " + bob));
  CHECK(has(text, "approved device"));
  CHECK_FALSE(has(text, "carol"));

  SECTION("a device key can outlast direct membership") {
    f.fake.members.erase(2);
    const auto remaining = for_person(bob);
    REQUIRE(remaining.at("access").size() == 1);
    CHECK(remaining.at("access")[0].at("kind") == "device");
    CHECK(remaining.at("access")[0].at("account_can_push") == false);
  }
  SECTION("removal leaves both author pairs open offline") {
    const auto removal = f.call(http::verb::delete_, base + "/github/contributors/2");
    REQUIRE(removal.at("outcome") == "removed");
    const auto after = for_person(bob);
    CHECK(after.at("access").empty());
    CHECK(after.at("authors") == before.at("authors"));
    CHECK(after.at("git_author_claims") == before.at("git_author_claims"));
    f.fake.sent.clear();
    const auto local = report("--offline --person " + bob);
    CHECK(local.at("access").at("status") == "offline");
    CHECK(local.at("access").at("checked_at").is_null());
    CHECK(local.at("items").at(0) == after);
    CHECK(f.fake.sent.empty());
  }
  SECTION("a renamed login keeps its ID and a replacement never inherits it") {
    f.fake.accounts[2] = "robert";
    f.fake.accounts[4] = "bob";
    f.fake.members.insert(4);
    const auto renamed = for_person(bob);
    CHECK(renamed.at("access").at(0).at("login") == "robert");
    CHECK(renamed.at("access").size() == 2);
    holder::project::ProjectRepo(f.db)
        .update_git_remote("shared", "git@elsewhere.example.org:alice/notes.git", 2);
    f.fake.sent.clear();
    const auto moved = report("--person " + bob);
    CHECK(moved.at("access").at("status") == "unsupported");
    CHECK(moved.at("items").at(0).at("access").empty());
    CHECK(moved.at("items").at(0).at("authors") == before.at("authors"));
    CHECK(f.fake.sent.empty());
  }
  SECTION("conflicting account claims do not assign the member or the device") {
    const auto other = associate(carol, "github.com", "id", "2");
    CHECK(for_person(bob).at("access").empty());
    CHECK(report("").at("access").dump().find("competing_claims") != std::string::npos);
    f.call(
        http::verb::post,
        base + "/claims/" + other.at("claim_id").get<std::string>() + "/withdraw"
    );
    CHECK(for_person(bob).at("access").size() == 2);
  }
  SECTION("a denied check leaves credit readable and never reuses an old answer") {
    f.fake.outsider = true;
    const auto denied = report("--person " + bob);
    CHECK(denied.at("access").at("status") == "unavailable");
    CHECK(denied.at("access").at("checked_at").is_null());
    CHECK(denied.at("items")[0].at("access").empty());
    CHECK(denied.at("items")[0].at("authors") == before.at("authors"));
    f.fake.online = false;
    CHECK(report("--person " + bob).at("access").at("reason") == "github_offline");
  }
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
  f.add_device();
  f.fake.keys[10]["title"] = "Holder — alice/notes — Bob's \u009b31mphone (bob, #2)";
  f.fake.members.erase(2);
  CHECK(has(f.cli("people" + shared).output, "  10  Bob's ?31mphone (bob)\nUse 'holderctl"));
  f.fake.members.insert(2);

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

  const auto status = json::parse(f.cli("status --json" + shared).output);
  CHECK(status["sharing"]["access"] == "admin");

  CHECK(has(f.cli("join" + shared).output, "You can already work on this project."));
  f.fake.outsider = true;
  const auto not_invited = f.cli("join" + shared);
  CHECK(not_invited.code != 0);
  CHECK(has(not_invited.output + not_invited.error, "no invitation"));
  CHECK(f.cli("logout").output == "Signed out.\n");

  for (const auto* wrong :
       {"",
        "nothing",
        "invite",
        "invite a b",
        "login --project Shared",
        "people --check",
        "join --check"}) {
    CAPTURE(wrong);
    CHECK(f.cli(wrong).code == 2);
  }
  CHECK(has(f.cli("--help").output, "holderctl github login"));
}
