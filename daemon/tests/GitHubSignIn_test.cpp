#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "github/GitHubSignIn.h"
#include "http_test_helpers.h"
#include "storage_http_test_server.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace github = holder::github;
using github::ErrorKind;
using github::SignInStatus;
using nlohmann::json;
using std::chrono::seconds;

namespace {

struct MemorySecrets : holder::privacy::SecretStore {
  std::optional<std::string> secret;
  bool fail = false;

  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string&)
      const override {
    if (fail) throw std::runtime_error("keyring locked");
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
    if (fail) throw std::runtime_error("keyring locked");
    secret = value;
  }
  void remove(const std::string&, const std::string&) override { secret.reset(); }
};

// GitHub's sign-in endpoints and a clock, both driven by the test.
struct Fixture {
  MemorySecrets secrets;
  std::mutex mutex;
  std::condition_variable_any changed;
  std::deque<std::pair<int, std::string>> answers; // status 0: no connection
  std::deque<int> account_failures; // statuses to answer before saying whose sign-in it is
  std::vector<std::pair<std::string, std::string>> requests;
  std::vector<seconds> waits;
  bool looking_up = false;
  long long clock = 1000;

  void answer(int status, const std::string& body) {
    {
      std::lock_guard lock(mutex);
      answers.emplace_back(status, body);
    }
    changed.notify_all();
  }
  void error(const std::string& name) { answer(200, json{{"error", name}}.dump()); }
  void code() {
    answer(200, R"({"device_code":"device","user_code":"WDJB-MJHT","expires_in":900,"interval":5,
                    "verification_uri":"https://github.com/login/device"})");
  }
  void tokens(int number) {
    const auto n = std::to_string(number);
    answer(
        200,
        json{
            {"access_token", "access-" + n},
            {"refresh_token", "refresh-" + n},
            {"expires_in", 28800}
        }.dump()
    );
  }

  github::SignInOptions options() {
    github::SignInOptions options;
    options.client_id = "client";
    options.sign_in = [this](const std::string& path, const std::string& form) {
      std::lock_guard lock(mutex);
      requests.emplace_back(path, form);
      if (answers.empty()) throw std::runtime_error("unexpected request");
      const auto [status, body] = answers.front();
      answers.pop_front();
      if (status == 0) throw github::TransportError("no connection");
      return github::HttpResponse{status, body, {}, false};
    };
    options.api = [this](const github::HttpRequest&, const std::string&) {
      std::lock_guard lock(mutex);
      if (!account_failures.empty()) {
        const auto status = account_failures.front();
        account_failures.pop_front();
        // The wait after it needs no new answer.
        looking_up = true;
        if (status == 0) throw github::TransportError("no connection");
        return github::HttpResponse{status, "", {}, false};
      }
      looking_up = false;
      return github::HttpResponse{200, R"({"id":2,"login":"bob"})", {}, false};
    };
    options.now = [this] {
      std::lock_guard lock(mutex);
      return clock;
    };
    // Each wait passes at once, but only when there's an answer for the check after it.
    options.wait = [this](std::stop_token stop, seconds time) {
      std::unique_lock lock(mutex);
      if (!changed.wait(lock, stop, [&] {
            return looking_up || !answers.empty();
          }))
        return;
      waits.push_back(time);
      clock += time.count();
    };
    return options;
  }

  github::SignInProgress finished(github::GitHubSignIn& sign_in, const std::string& id) {
    for (int i = 0; i < 1000; ++i) {
      const auto progress = sign_in.progress(id);
      if (progress && progress->status != SignInStatus::Pending) return *progress;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    throw std::runtime_error("the sign-in never finished");
  }
  void pass(long long time) {
    std::lock_guard lock(mutex);
    clock += time;
  }
};

template <class Call> ErrorKind error_of(Call call) {
  try {
    call();
  } catch (const github::GitHubError& error) {
    return error.kind;
  }
  throw std::runtime_error("expected a GitHubError");
}

} // namespace

TEST_CASE("Typing the code on GitHub signs the daemon in", "[github][sign-in]") {
  Fixture f;
  {
    github::GitHubSignIn sign_in(f.secrets, f.options());
    CHECK_FALSE(sign_in.account().has_value());
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::Unauthorized);

    f.code();
    const auto started = sign_in.start();
    CHECK(started.status == SignInStatus::Pending);
    CHECK(started.user_code == "WDJB-MJHT");
    CHECK(started.verification_url == "https://github.com/login/device");
    CHECK(started.expires_at == 1900);
    // Starting again while it waits shows the same code.
    CHECK(sign_in.start().id == started.id);
    CHECK_FALSE(sign_in.progress("another").has_value());

    f.error("authorization_pending");
    f.answer(200, R"({"error":"slow_down","interval":12})");
    f.answer(0, "");
    f.answer(502, "<html>");
    f.tokens(1);
    const auto done = f.finished(sign_in, started.id);
    CHECK(done.status == SignInStatus::Connected);
    CHECK(done.user_code.empty());
    CHECK(sign_in.account()->account.login == "bob");
    CHECK(sign_in.access_token() == "access-1");
    CHECK(sign_in.client()->client.authenticated_user().id == 2);
  }
  // Never sooner than GitHub allows.
  CHECK(
      f.waits == std::vector<seconds>{seconds(5), seconds(5), seconds(12), seconds(17), seconds(22)}
  );
  CHECK(
      f.requests[0] == std::pair<std::string, std::string>{"/login/device/code", "client_id=client"}
  );
  CHECK(f.requests[1].first == "/login/oauth/access_token");
  CHECK(f.requests[1].second.find("device_code=device") != std::string::npos);

  // After a restart.
  github::GitHubSignIn again(f.secrets, f.options());
  CHECK(again.account()->account.id == 2);
  CHECK(again.access_token() == "access-1");
  again.sign_out();
  CHECK_FALSE(again.account().has_value());
  CHECK_FALSE(f.secrets.secret.has_value());
}

TEST_CASE("A sign-in that doesn't finish says why, and another can start", "[github][sign-in]") {
  Fixture f;
  github::GitHubSignIn sign_in(f.secrets, f.options());
  f.code();
  const auto id = sign_in.start().id;
  auto expected = SignInStatus::Failed;
  SECTION("declined") {
    f.error("access_denied");
    expected = SignInStatus::Declined;
  }
  SECTION("expired, by GitHub") {
    f.error("expired_token");
    expected = SignInStatus::Expired;
  }
  SECTION("expired, by the clock") {
    f.pass(900);
    f.error("authorization_pending");
    expected = SignInStatus::Expired;
  }
  SECTION("refused") { f.error("incorrect_device_code"); }
  SECTION("the sign-in can't be saved") {
    f.secrets.fail = true;
    f.tokens(1);
  }
  SECTION("cancelled") {
    CHECK_FALSE(sign_in.cancel("another"));
    CHECK(sign_in.cancel(id));
    CHECK_FALSE(sign_in.cancel(id));
    expected = SignInStatus::Cancelled;
  }
  SECTION("signed out meanwhile") {
    sign_in.sign_out();
    expected = SignInStatus::Cancelled;
  }
  CHECK(f.finished(sign_in, id).status == expected);
  CHECK_FALSE(f.secrets.secret.has_value());
  f.secrets.fail = false;
  CHECK_FALSE(sign_in.account().has_value());

  {
    std::lock_guard lock(f.mutex);
    f.answers.clear();
  }
  f.code();
  CHECK(sign_in.start().id != id);
}

TEST_CASE("A passing problem after approval doesn't lose the sign-in", "[github][sign-in]") {
  Fixture f;
  github::GitHubSignIn sign_in(f.secrets, f.options());
  f.code();
  auto expected = SignInStatus::Connected;
  SECTION("waited out") { f.account_failures = {0, 502, 429}; }
  SECTION("refused, not passing") {
    f.account_failures = {401};
    expected = SignInStatus::Failed;
  }
  SECTION("not for ever") {
    f.account_failures.assign(1000, 0);
    expected = SignInStatus::Failed;
  }
  const auto id = sign_in.start().id;
  f.tokens(1);
  CHECK(f.finished(sign_in, id).status == expected);
  CHECK(sign_in.account().has_value() == (expected == SignInStatus::Connected));
}

TEST_CASE("No code means no sign-in to wait for", "[github][sign-in]") {
  Fixture f;
  github::GitHubSignIn sign_in(f.secrets, f.options());
  const auto start = [&] {
    return error_of([&] {
      sign_in.start();
    });
  };
  f.answer(400, R"({"error":"device_flow_disabled"})");
  CHECK(start() == ErrorKind::Forbidden);
  f.answer(0, "");
  CHECK(start() == ErrorKind::Offline);
  f.answer(429, "");
  CHECK(start() == ErrorKind::RateLimited);
  f.answer(500, "<html>");
  CHECK(start() == ErrorKind::Unexpected);
  // The page is opened in a browser, so it has to be GitHub's.
  f.answer(200, R"({"device_code":"d","user_code":"c","expires_in":900,"interval":5,
                    "verification_uri":"https://github.com.example/login"})");
  CHECK(start() == ErrorKind::Unexpected);
}

TEST_CASE("An expired token is refreshed, once, and kept", "[github][sign-in]") {
  Fixture f;
  f.secrets.secret = json{
      {"account_id", 2},
      {"login", "bob"},
      {"access_token", "access-1"},
      {"refresh_token", "refresh-1"},
      {"expires_at", 1050},
      {"rejected", false}
  }.dump();
  github::GitHubSignIn sign_in(f.secrets, f.options());

  SECTION("refreshed") {
    f.tokens(2);
    CHECK(sign_in.access_token() == "access-2");
    CHECK(sign_in.access_token() == "access-2");
    REQUIRE(f.requests.size() == 1);
    CHECK(
        f.requests[0].second == "client_id=client&grant_type=refresh_token&refresh_token=refresh-1"
    );
    CHECK(json::parse(*f.secrets.secret)["refresh_token"] == "refresh-2");
  }
  SECTION("a new token that couldn't be saved is kept and saved later") {
    f.tokens(2);
    (void)sign_in.account();
    f.secrets.fail = true;
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::KeyringUnavailable);
    f.secrets.fail = false;
    CHECK(sign_in.access_token() == "access-2");
    CHECK(f.requests.size() == 1);
    CHECK(json::parse(*f.secrets.secret)["refresh_token"] == "refresh-2");
  }
  SECTION("a new token still waits to be saved after another sign-in fails") {
    f.tokens(2);
    (void)sign_in.account();
    f.secrets.fail = true;
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::KeyringUnavailable);
    f.code();
    const auto id = sign_in.start().id;
    f.tokens(3);
    CHECK(f.finished(sign_in, id).status == SignInStatus::Failed);
    f.secrets.fail = false;
    CHECK(sign_in.access_token() == "access-2");
    CHECK(json::parse(*f.secrets.secret)["refresh_token"] == "refresh-2");
  }
  SECTION("refused: sign in again") {
    f.error(GENERATE(as<std::string>{}, "bad_refresh_token", "incorrect_client_credentials"));
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::Unauthorized);
    CHECK(sign_in.account()->needs_sign_in);
    CHECK(sign_in.account()->account.login == "bob");
    // Without asking GitHub again, even after a restart.
    github::GitHubSignIn again(f.secrets, f.options());
    CHECK(error_of([&] {
            again.access_token();
          }) == ErrorKind::Unauthorized);
    CHECK(f.requests.size() == 1);
  }
  SECTION("a passing problem keeps the sign-in") {
    f.answer(0, "");
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::Offline);
    f.answer(429, "");
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::RateLimited);
    f.answer(503, "<html>");
    CHECK(error_of([&] {
            sign_in.access_token();
          }) == ErrorKind::Unexpected);
    CHECK_FALSE(sign_in.account()->needs_sign_in);
    f.tokens(2);
    CHECK(sign_in.access_token() == "access-2");
  }
}

TEST_CASE("A sign-in GitHub stops accepting is noticed when it's used", "[github][sign-in]") {
  Fixture f;
  const bool can_refresh = GENERATE(true, false);
  f.secrets.secret = json{
      {"account_id", 2},
      {"login", "bob"},
      {"access_token", "access-1"},
      {"refresh_token", can_refresh ? "refresh-1" : ""},
      {"expires_at", can_refresh ? 90000 : 0},
      {"rejected", false}
  }.dump();
  github::GitHubSignIn sign_in(f.secrets, f.options());
  auto client = sign_in.client()->client;
  bool works = false;
  if (!can_refresh) {
    f.account_failures = {401};
  } else {
    SECTION("only that token was refused") {
      f.account_failures = {401};
      f.tokens(2);
      works = true;
    }
    SECTION("the person revoked it") {
      f.account_failures = {401};
      f.error("bad_refresh_token");
    }
    SECTION("the new token is refused too") {
      f.account_failures = {401, 401};
      f.tokens(2);
    }
  }
  if (works) {
    CHECK(client.authenticated_user().login == "bob");
    CHECK(sign_in.access_token() == "access-2");
  } else {
    CHECK(error_of([&] {
            client.authenticated_user();
          }) == ErrorKind::Unauthorized);
  }
  CHECK(sign_in.account()->needs_sign_in == !works);
  CHECK(sign_in.client().has_value() == works);
  CHECK(json::parse(*f.secrets.secret)["rejected"] == !works);
}

TEST_CASE("What one sign-in started doesn't go on as the next", "[github][sign-in]") {
  Fixture f;
  f.secrets.secret = json{
      {"account_id", 1},
      {"login", "alice"},
      {"access_token", "access-0"},
      {"refresh_token", "refresh-0"},
      {"expires_at", 1050}, // so its first use refreshes it
      {"rejected", false}
  }.dump();
  std::vector<std::string> tokens;
  auto options = f.options();
  options.api = [&,
                 api = options.api](const github::HttpRequest& request, const std::string& token) {
    tokens.push_back(token);
    return api(request, token);
  };
  github::GitHubSignIn sign_in(f.secrets, std::move(options));
  auto alices = sign_in.client();
  REQUIRE(alices.has_value());
  CHECK(alices->account_id == 1);
  f.tokens(1);
  alices->client.authenticated_user();
  CHECK(tokens == std::vector<std::string>{"access-1"}); // a refresh is still the same sign-in

  sign_in.sign_out();
  CHECK_FALSE(sign_in.client().has_value());
  const auto refused = [&] {
    alices->client.authenticated_user();
  };
  CHECK(error_of(refused) == ErrorKind::Unauthorized);
  f.code();
  const auto id = sign_in.start().id;
  f.tokens(2);
  REQUIRE(f.finished(sign_in, id).status == SignInStatus::Connected);
  tokens.clear();
  CHECK(error_of(refused) == ErrorKind::Unauthorized);
  CHECK(tokens.empty());

  // That doesn't count against the new one.
  auto bobs = sign_in.client();
  REQUIRE(bobs.has_value());
  CHECK(bobs->account_id == 2);
  bobs->client.authenticated_user();
  CHECK(tokens == std::vector<std::string>{"access-2"});
}

TEST_CASE("Signing out doesn't wait for a refresh, and wins over it", "[github][sign-in]") {
  Fixture f;
  f.secrets.secret = json{
      {"account_id", 2},
      {"login", "bob"},
      {"access_token", "access-1"},
      {"refresh_token", "refresh-1"},
      {"expires_at", 1050},
      {"rejected", false}
  }.dump();
  auto options = f.options();
  std::optional<github::GitHubSignIn> sign_in;
  options.sign_in = [&](const std::string&, const std::string&) {
    // While GitHub is answering. This would deadlock if they shared the refresh's lock.
    CHECK(sign_in->account()->account.login == "bob");
    sign_in->sign_out();
    return github::HttpResponse{
        200,
        R"({"access_token":"access-2","refresh_token":"refresh-2","expires_in":28800})",
        {},
        false
    };
  };
  sign_in.emplace(f.secrets, std::move(options));
  CHECK(error_of([&] {
          sign_in->access_token();
        }) == ErrorKind::Unauthorized);
  CHECK_FALSE(sign_in->account().has_value());
  CHECK_FALSE(f.secrets.secret.has_value());
}

TEST_CASE("A saved sign-in that can't be read counts as signed out", "[github][sign-in]") {
  Fixture f;
  f.secrets.secret = GENERATE(as<std::string>{}, "not json", "{}", "[]");
  github::GitHubSignIn sign_in(f.secrets, f.options());
  CHECK_FALSE(sign_in.account().has_value());
}

TEST_CASE("The GitHub App can be replaced for development", "[github][sign-in]") {
  {
    holder::test::EnvGuard id{"HOLDER_GITHUB_CLIENT_ID", std::string("development")};
    CHECK(github::github_client_id() == "development");
  }
  holder::test::EnvGuard id{"HOLDER_GITHUB_CLIENT_ID", std::nullopt};
  CHECK(github::github_client_id() == "Iv23linTTVwa07QTSWAB");
}

TEST_CASE("Closing the daemon ends a sign-in that is waiting", "[github][sign-in]") {
  Fixture f;
  auto options = f.options();
  options.wait = {}; // the real wait, of 5 seconds
  f.code();
  const auto before = std::chrono::steady_clock::now();
  {
    github::GitHubSignIn sign_in(f.secrets, std::move(options));
    sign_in.start();
  }
  CHECK(std::chrono::steady_clock::now() - before < seconds(4));
}

TEST_CASE("Sign-in forms go to github.com over verified TLS", "[github][sign-in]") {
  using Server = holder::test::StorageHttpTestServer;
  holder::test::EnvGuard trust{"SSL_CERT_FILE", Server::certificate_file()};
  Server server(
      [](const Server::Request&) {
        return Server::response(200, "{}");
      },
      true
  );
  const auto send = github::https_sign_in_transport({seconds(10), server.address()});
  CHECK(send("/login/device/code", "client_id=client").status == 200);
  server.stop();
  server.rethrow_error();
  REQUIRE(server.requests().size() == 1);
  const auto& request = server.requests()[0];
  CHECK(request["Host"] == "github.com");
  CHECK(request["Accept"] == "application/json");
  CHECK(request["Content-Type"] == "application/x-www-form-urlencoded");
  CHECK(request["Authorization"].empty());
  CHECK(request.body() == "client_id=client");
}
