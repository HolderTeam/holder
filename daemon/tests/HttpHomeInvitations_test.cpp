#include "api/Contract.h"
#include "capi/Context.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "home/DeviceInvitations.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/ShareHome.h"
#include "http_test_helpers.h"
#include "platform/Paths.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>

#include <atomic>
#include <fstream>
#include <functional>
#include <set>
#include <thread>

namespace contract = holder::contract;
namespace fs = std::filesystem;
namespace http = boost::beast::http;
namespace home = holder::home;
using nlohmann::json;

namespace {

// Leads the server's addresses to folders in [servers].
class Servers {
 public:
  explicit Servers(const fs::path& servers) {
    git_libgit2_init(); // Which would forget the path if it came later.
    fs::create_directories(servers);
    std::ofstream(servers / ".gitconfig")
        << "[url \"" << servers.generic_string() << "/\"]\n"
        << "\tinsteadOf = https://git.example.com/\n"
        << "[url \"file://" << servers.generic_string() << "/refused/\"]\n" // Never there.
        << "\tinsteadOf = https://private.example.com/\n";
    set(servers.generic_string().c_str());
    git_repository* made = nullptr;
    REQUIRE(git_repository_init(&made, (servers / "home.git").generic_string().c_str(), 1) == 0);
    git_repository_free(made);
  }
  ~Servers() {
    set(nullptr);
    git_libgit2_shutdown();
  }
  Servers(const Servers&) = delete;
  Servers& operator=(const Servers&) = delete;

 private:
  static void set(const char* path) {
    git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, GIT_CONFIG_LEVEL_GLOBAL, path);
  }
};

// As somebody's GitHub sign-in: their Home's own address refuses everybody else.
class SignedIn : public holder::git::GitCredentialProvider {
 public:
  explicit SignedIn(const fs::path& servers)
      : home_((servers / "home.git").generic_string()) {}
  std::optional<std::string> signed_in_url(const std::string& /*url*/) override { return home_; }
  bool acquire(git_credential**, const char*, const char*, unsigned int) override { return false; }

 private:
  std::string home_;
};

struct Fixture {
  explicit Fixture(bool synced = true, bool on = true, bool needs_sign_in = false)
      : data_env("XDG_DATA_HOME", (dir / "data").string()),
        config_env("XDG_CONFIG_HOME", (dir / "config").string()),
        cache_env("XDG_CACHE_HOME", (dir / "cache").string()),
        keystore_env("HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()) {
    fs::create_directories(dir / "keys");
    holder::index::FtsIndexer fts(db);
    holder::git::RealGitOps git;
    if (needs_sign_in) {
      credentials = std::make_shared<SignedIn>(dir / "servers");
      git.set_credential_provider(credentials);
    }
    holder_context context(db, fts, &git);
    context.projects_root = dir / "projects";
    home_id = contract::ensure_home_project(context).project->project_id;
    holder::project::ProjectRepo(db).update_git_remote(
        home_id,
        needs_sign_in ? "https://private.example.com/home.git" : "https://git.example.com/home.git",
        5
    );
    if (synced)
      REQUIRE(holder::sync::run_project_sync(
                  db,
                  &fts,
                  git,
                  home_id,
                  {.pull = false, .push = true, .branch = "", .now = 5}
      )
                  .succeeded());
    home::name_this_device(dir, {"laptop", ""});
    invitations.emplace(home::DeviceInvitationOptions{
        .db_path = dir / "holder.db",
        .folder = dir / "add-device",
        .credentials =
            [this] {
              return credentials;
            },
        .now =
            [this] {
              return now.load();
            },
        .check_every = std::chrono::milliseconds(20),
    });
    server.emplace(
        "127.0.0.1",
        0,
        db,
        "token",
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        holder::api::ConcurrencyProfile{},
        std::nullopt,
        nullptr,
        nullptr,
        on ? &*invitations : nullptr
    );
    bound = server->start();
    thread = std::make_unique<holder::test::HttpServerThreadGuard>(*server, signals);
    REQUIRE(holder::test::wait_for_http_health_ready(bound.bind, bound.port, "token"));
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

  // The attempt, once it has left [status].
  json after(const std::string& attempt, const std::string& status) {
    auto found = call(http::verb::get, attempt);
    for (int i = 0; i < 1000 && found["status"] == status; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      found = call(http::verb::get, attempt);
    }
    INFO(found.dump());
    REQUIRE(found["status"] != status);
    return found;
  }

  std::string start() {
    const auto started = call(http::verb::post, "/home/invitations");
    CHECK(started["status"] == "starting");
    CHECK(started["code"].is_null());
    CHECK(started["home"].is_null());
    return "/home/invitations/" + started["invitation_id"].get<std::string>();
  }

  void ask(home::HomeJoining& joining, const std::string& name) {
    joining.ask({.credentials = credentials}, dir / name, name, 5);
  }

  std::string number(home::HomeJoining& joining) {
    for (int i = 0; i < 500; ++i) {
      if (auto shown = joining.number()) return *shown;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    FAIL("no number came");
    return {};
  }

  std::vector<home::HomeDevice> devices() {
    return home::list_home_devices(*holder::project::ProjectRepo(db).get(home_id));
  }

  // The computer lists itself when Home syncs.
  std::set<std::string> device_names() {
    std::set<std::string> names;
    for (const auto& device : devices())
      names.insert(device.name);
    return names;
  }

  const fs::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard data_env, config_env, cache_env, keystore_env;
  Servers servers{dir / "servers"};
  std::atomic<long long> now = 1'000'000;
  std::shared_ptr<holder::git::GitCredentialProvider> credentials =
      std::make_shared<holder::git::SshAgentAndFileCredentialProvider>();
  std::string home_id;
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  std::optional<home::DeviceInvitations> invitations;
  std::optional<holder::api::HttpServer> server;
  holder::api::HttpServer::BoundInfo bound;
  holder::core::SignalHandler signals;
  std::unique_ptr<holder::test::HttpServerThreadGuard> thread;
};

} // namespace

TEST_CASE("A device is added to Home over HTTP by the number it shows", "[http][share-home]") {
  Fixture f;
  const auto attempt = f.start();
  auto found = f.after(attempt, "starting");
  REQUIRE(found["status"] == "waiting_for_device");
  CHECK(found["expires_at"] == 1'000'600);
  CHECK(found["device_name"].is_null());
  // Another window gets the same one.
  CHECK(f.call(http::verb::post, "/home/invitations")["code"] == found["code"]);
  const json right{{"number", "123456"}};
  CHECK(
      f.call(http::verb::post, attempt + "/number", right, http::status::conflict)["code"] ==
      "not_waiting"
  );

  home::HomeJoining joining(found["code"].get<std::string>());
  CHECK(found["home"]["server"] == joining.server());
  CHECK(found["home"]["account"].is_null());
  CHECK(found["home"]["computer"] == "laptop");
  CHECK(joining.home().home_code == f.home_id.substr(f.home_id.size() - 12));
  CHECK(
      home::to_compare(joining.home()).home_code == found["home"]["home_code"].get<std::string>()
  );
  f.ask(joining, "Pixel");
  const auto number = f.number(joining);
  found = f.after(attempt, "waiting_for_device");
  CHECK(found["status"] == "waiting_for_number");
  CHECK(found["device_name"] == "Pixel");
  CHECK(found["wrong_number"] == false);

  f.call(http::verb::post, attempt + "/number", {{"number", "12"}}, http::status::bad_request);
  const std::string wrong = number == "000000" ? "000001" : "000000";
  f.call(http::verb::post, attempt + "/number", {{"number", wrong}});
  found = f.after(attempt, "sending");
  CHECK(found["status"] == "waiting_for_number");
  CHECK(found["wrong_number"] == true);
  CHECK(f.devices().empty());

  SECTION("the right one") {
    f.call(http::verb::post, attempt + "/number", {{"number", number}});
    found = f.after(attempt, "sending");
    CHECK(found["status"] == "sent");
    CHECK(found["code"].is_null());
    CHECK(f.device_names() == std::set<std::string>{"laptop", "Pixel"});
    // Stopping it now changes nothing.
    CHECK(f.call(http::verb::delete_, attempt)["status"] == "sent");
  }
  SECTION("three wrong ones") {
    f.call(http::verb::post, attempt + "/number", {{"number", wrong}});
    CHECK(f.after(attempt, "sending")["status"] == "waiting_for_number");
    f.call(http::verb::post, attempt + "/number", {{"number", wrong}});
    CHECK(f.after(attempt, "sending")["status"] == "wrong_numbers");
    CHECK(f.devices().empty());
  }
  SECTION("cancelled") {
    found = f.call(http::verb::delete_, attempt);
    CHECK(found["status"] == "cancelled");
    CHECK(found["code"].is_null());
    // The next one doesn't wait for it, and takes its place.
    const auto next = f.start();
    CHECK(f.after(next, "starting")["status"] == "waiting_for_device");
    CHECK(
        f.call(http::verb::get, attempt, json::object(), http::status::not_found)["code"] ==
        "not_found"
    );
  }
}

TEST_CASE("A device is added to a Home that needs the person's sign-in", "[http][share-home]") {
  Fixture f(true, true, true);
  const auto attempt = f.start();
  auto found = f.after(attempt, "starting");
  REQUIRE(found["status"] == "waiting_for_device");
  home::HomeJoining joining(found["code"].get<std::string>());
  f.ask(joining, "Pixel");
  const auto number = f.number(joining);
  CHECK(f.after(attempt, "waiting_for_device")["status"] == "waiting_for_number");
  f.call(http::verb::post, attempt + "/number", {{"number", number}});
  CHECK(f.after(attempt, "sending")["status"] == "sent");
  CHECK(f.device_names() == std::set<std::string>{"laptop", "Pixel"});
}

TEST_CASE("Adding a device says why it ended", "[http][share-home]") {
  SECTION("too late") {
    Fixture f;
    const auto attempt = f.start();
    REQUIRE(f.after(attempt, "starting")["status"] == "waiting_for_device");
    f.now += 601;
    CHECK(f.after(attempt, "waiting_for_device")["status"] == "expired");
  }
  SECTION("the clock was put back") {
    Fixture f;
    const auto attempt = f.start();
    REQUIRE(f.after(attempt, "starting")["status"] == "waiting_for_device");
    f.now -= 5;
    const auto found = f.after(attempt, "waiting_for_device");
    CHECK(found["status"] == "failed");
    CHECK(found["message"] == "this computer's clock was put back, so the code ended");
  }
  SECTION("two devices") {
    Fixture f;
    const auto attempt = f.start();
    const auto code = f.after(attempt, "starting")["code"].get<std::string>();
    home::HomeJoining first(code);
    home::HomeJoining second(code);
    f.ask(first, "one");
    f.number(first);
    REQUIRE(f.after(attempt, "waiting_for_device")["status"] == "waiting_for_number");
    f.ask(second, "two");
    CHECK(f.after(attempt, "waiting_for_number")["status"] == "two_devices");
  }
  SECTION("Home doesn't sync yet") {
    Fixture f(false);
    const auto found = f.after(f.start(), "starting");
    CHECK(found["status"] == "failed");
    CHECK(found["message"] == "Home has to sync before another device can join it");
  }
}

TEST_CASE("Adding a device is off unless it's turned on", "[http][share-home]") {
  Fixture f(false, false);
  CHECK(
      f.call(
          http::verb::post,
          "/home/invitations",
          json::object(),
          http::status::service_unavailable
      )["code"] == "add_device_unavailable"
  );
  const holder::test::EnvGuard unset("HOLDER_UNREVIEWED_ADD_DEVICE", "");
  CHECK_FALSE(home::adding_devices_is_on());
  const holder::test::EnvGuard on("HOLDER_UNREVIEWED_ADD_DEVICE", "1");
  CHECK(home::adding_devices_is_on());
}
