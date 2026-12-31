#include "TestCommand.h"
#include "ai/AiProviderSettingRepo.h"
#include "api/support/Time.h"
#include "auth/chadjeopardy/SessionManager.h"
#include "auth/chadjeopardy/SessionStore.h"
#include "http_test_helpers.h"
#include "platform/Fs.h"
#include "platform/Paths.h"
#include "platform/ServerInfo.h"
#include "privacy/SecretStore.h"

#include <memory>

namespace {

namespace http = boost::beast::http;
using holder::auth::chadjeopardy::SavedSession;
using holder::auth::chadjeopardy::SessionStore;
using nlohmann::json;

constexpr char kPlanScope[] = "chatgpt.tokens.use.direct";
constexpr char kKey[] = "test-key-1234567890";

// A running daemon with two accounts signed in. [app] asks it what the desktop app would, and [ctl]
// runs holderctl beside it.
class ProviderFixture {
 public:
  ProviderFixture()
      : data_env("XDG_DATA_HOME", (dir / "data").string()),
        config_env("XDG_CONFIG_HOME", (dir / "config").string()),
        cache_env("XDG_CACHE_HOME", (dir / "cache").string()),
        keystore_env("HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string()),
        catalog_env("HOLDER_AI_CATALOG_PATH", DAEMON_AI_CATALOG_PATH),
        db(holder::test::open_db_with_schema(dir / "holder.db")),
        server("127.0.0.1", 0, db, token, nullptr, nullptr) {
    paths.ensure_dirs();
    const auto secrets = holder::privacy::make_default_secret_store(paths.server_dir());
    const auto later = holder::api::support::now_epoch_seconds() + 600;
    // Without a refresh token, disconnecting has nothing to revoke and stays off the network.
    SessionStore(paths.server_dir(), *secrets)
        .save(
            {"urn:uuid:test",
             "first",
             {SavedSession{
                  {"first", "subject"},
                  "one@example.test",
                  {"access", "", "id", kPlanScope, 600},
                  later
              },
              SavedSession{
                  {"second", "other-subject"},
                  "two@example.test",
                  {"access", "", "id", "openid", 600},
                  later
              }}}
        );
    bound = server.start();
    thread = std::make_unique<holder::test::HttpServerThreadGuard>(server, signals);
    REQUIRE(holder::test::wait_for_http_health_ready(bound.bind, bound.port, token));
    holder::core::ServerInfo info;
    info.pid = holder::core::current_pid();
    info.bind = bound.bind;
    info.port = static_cast<int>(bound.port);
    info.auth_token = token;
    holder::core::write_server_info(paths.info_path(), info);
  }

  json app(
      http::verb method,
      const std::string& path,
      const json& body = json::object(),
      http::status status = http::status::ok
  ) {
    return holder::test::http_json_request(
        bound.bind,
        bound.port,
        token,
        method,
        "/ai/providers" + path,
        body,
        status
    );
  }

  std::string ctl(const std::string& args, int expected = 0, const std::string& input = "") {
    const auto in = dir / "cli.in";
    const auto out = dir / "cli.out";
    holder::core::RealFs fs;
    fs.write_file(in, input);
    const auto command = std::string("\"") + HOLDER_CTL_PATH + "\" ai provider " + args + " < \"" +
                         in.string() + "\" > \"" + out.string() + "\" 2>&1";
    const int code = holder::test::run_system_command(command);
    auto output = fs.read_file(out);
    std::erase(output, '\r'); // Windows ends each line with it.
    INFO(output);
    CHECK((code == 0) == (expected == 0));
    return output;
  }

  json ctl_json(const std::string& args, const std::string& input = "") {
    return json::parse(ctl(args + " --json", 0, input));
  }

  // Loses the key the saved accounts are encrypted with, before the daemon has read them.
  void break_sign_in() {
    holder::privacy::make_default_secret_store(paths.server_dir())
        ->remove("holder.ai_provider_sessions", "chadjeopardy");
  }

  holder::platform::Db& database() { return db; }

 private:
  const std::filesystem::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard data_env, config_env, cache_env, keystore_env, catalog_env;
  const holder::core::Paths paths = holder::core::Paths::resolve("holder");
  holder::platform::Db db;
  const std::string token = "private-daemon-token";
  holder::api::HttpServer server;
  holder::api::HttpServer::BoundInfo bound;
  holder::core::SignalHandler signals;
  std::unique_ptr<holder::test::HttpServerThreadGuard> thread;
};

} // namespace

TEST_CASE("The app and holderctl share one provider sign-in", "[holderctl][provider-session]") {
  ProviderFixture f;
  const auto accounts = [&] {
    return f.app(http::verb::get, "/chadjeopardy/accounts").at("data");
  };

  SECTION("Accounts and the active one are the same in both") {
    const auto plan = f.ctl_json("status chadjeopardy").at("plan");
    CHECK(plan.at("accounts") == accounts());
    CHECK_FALSE(plan.contains("error"));
    f.app(http::verb::put, "/chadjeopardy/accounts/second/active");
    CHECK(f.ctl_json("status chadjeopardy").at("plan").at("accounts").at(1).at("active") == true);
    f.ctl("use chadjeopardy first");
    CHECK(accounts().at(0).at("active") == true);
  }

  SECTION("Signing out in either signs out of the other") {
    f.ctl("logout chadjeopardy second");
    REQUIRE(accounts().size() == 1);
    CHECK(accounts().at(0).at("id") == "first");
    f.app(http::verb::delete_, "/chadjeopardy/accounts/first");
    CHECK(f.ctl("status chadjeopardy").starts_with("Plan: not connected\n"));
  }

  SECTION("A sign-in started in one is the one the other sees") {
    const auto started = f.app(http::verb::post, "/chadjeopardy/sign-in").at("data");
    const auto id = started.at("id").get<std::string>();
    CHECK(started.at("status") == "pending");
    CHECK(f.ctl_json("cancel chadjeopardy " + id).at("status") == "cancelled");
    const auto after = f.app(http::verb::get, "/chadjeopardy/sign-in/" + id).at("data");
    CHECK(after.at("status") == "cancelled");
  }
}

TEST_CASE("holderctl reports the plan and the API key separately", "[holderctl][ai-credentials]") {
  ProviderFixture f;
  CHECK(
      f.ctl("status chadjeopardy") ==
      "Plan: ready\n* first  one@example.test\n  second  two@example.test (plan permission "
      "missing)\nAPI key: not set\n"
  );

  const auto saved = f.ctl("set-key chadjeopardy", 0, std::string(" ") + kKey + "\r\n");
  CHECK(saved.find("API key: ready (tes") != saved.npos);
  CHECK(saved.find(kKey) == saved.npos);
  const auto keys = f.app(http::verb::get, "/credentials").at("data").at("providers");
  REQUIRE(keys.size() == 1);
  CHECK(keys.at(0).at("provider") == "chadjeopardy");

  // Each has its own switch.
  holder::ai::AiProviderSettingRepo(f.database()).upsert("chadjeopardy-plan", false, 1);
  auto status = f.ctl("status chadjeopardy");
  CHECK(status.starts_with("Plan: switched off\n"));
  CHECK(status.find("API key: ready (") != status.npos);
  holder::ai::AiProviderSettingRepo(f.database()).upsert("chadjeopardy-plan", true, 2);
  f.app(http::verb::put, "/settings", {{"provider", "chadjeopardy"}, {"enabled", false}});
  status = f.ctl("status chadjeopardy");
  CHECK(status.starts_with("Plan: ready\n"));
  CHECK(status.find("API key: switched off (") != status.npos);

  f.app(http::verb::put, "/chadjeopardy/accounts/second/active");
  CHECK(f.ctl("status chadjeopardy").starts_with("Plan: not ready\n"));

  const auto removed = f.ctl_json("remove-key chadjeopardy");
  CHECK(removed.at("api_key").at("configured") == false);
  CHECK(f.app(http::verb::get, "/chadjeopardy/accounts").at("data").size() == 2);
  CHECK(f.app(http::verb::get, "/credentials").at("data").at("providers").empty());
}

TEST_CASE(
    "An unreadable sign-in doesn't get in the way of an API key",
    "[holderctl][ai-credentials]"
) {
  ProviderFixture f;
  f.break_sign_in();
  const auto status = f.ctl("status chadjeopardy");
  CHECK(status.starts_with("Plan: can't be read\n  Saved sign-in data cannot be decrypted."));
  CHECK(status.ends_with("\nAPI key: not set\n"));

  CHECK(f.ctl("set-key chadjeopardy", 0, kKey).starts_with("API key: ready ("));
  CHECK(f.ctl("status chadjeopardy").find("\nAPI key: ready (") != std::string::npos);
  const auto as_json = f.ctl_json("status chadjeopardy");
  CHECK(as_json.at("plan").at("accounts").empty());
  const auto error = as_json.at("plan").at("error").get<std::string>();
  CHECK(error.find("cannot be decrypted") != error.npos);
  CHECK(as_json.at("api_key").at("enabled") == true);
  CHECK(f.ctl("remove-key chadjeopardy") == "API key: not set\n");
}

TEST_CASE("holderctl sets API keys for providers without a plan", "[holderctl][ai-credentials]") {
  ProviderFixture f;
  CHECK(f.ctl("status Mechatropic") == "API key: not set\n");
  const auto status = f.ctl_json("set-key Mechatropic", kKey);
  CHECK(status.at("provider") == "mechatropic");
  CHECK(f.ctl_json("status mechatropic").at("plan").is_null());
  CHECK(status.at("api_key").at("enabled") == true);

  CHECK(f.ctl("set-key mechatropic", 1, "\n").find("No API key was given.") != std::string::npos);
  CHECK(f.ctl("set-key nobody", 1, kKey).find("Unknown provider") != std::string::npos);
  // A key given as an argument would stay in the shell's history.
  CHECK(f.ctl(std::string("set-key mechatropic ") + kKey, 1).find("Usage:") != std::string::npos);
  CHECK(f.app(http::verb::get, "/credentials").at("data").at("providers").size() == 1);
}
