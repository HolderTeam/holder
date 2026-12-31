#include "ChadJeopardyTestTokens.h"
#include "api/support/Time.h"
#include "api/support/UrlQuery.h"
#include "auth/chadjeopardy/SessionManager.h"
#include "identity/Uuid.h"
#include "platform/Fs.h"

#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <nlohmann/json.hpp>

#include <future>

namespace {

using namespace holder::auth::chadjeopardy;
namespace http = boost::beast::http;
using tcp = boost::asio::ip::tcp;

struct TempDirectory {
  std::filesystem::path path = std::filesystem::temp_directory_path() / holder::identity::uuid_v4();
  ~TempDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

constexpr char kClient[] = "oaiapp_test";
constexpr char kSubject[] = "subject";
constexpr char kPlanScope[] = "chatgpt.tokens.use.direct";

auto auth_parameters(const SignInProgress& started) {
  const auto url = std::string_view(started.authorization_url);
  return holder::api::support::decode_query(url.substr(url.find('?') + 1));
}

unsigned request_callback(const std::string& redirect, const std::string& query) {
  const auto port_start = redirect.find(':', redirect.find("//") + 2) + 1;
  const auto path = redirect.find('/', port_start);
  const auto port = static_cast<unsigned short>(
      std::stoi(redirect.substr(port_start, path - port_start))
  );
  boost::asio::io_context io;
  tcp::socket socket(io);
  socket.connect({boost::asio::ip::address_v4::loopback(), port});
  http::request<http::empty_body> request{http::verb::get, redirect.substr(path) + '?' + query, 11};
  request.set(http::field::host, "127.0.0.1:" + std::to_string(port));
  http::write(socket, request);
  boost::beast::flat_buffer buffer;
  http::response<http::string_body> response;
  http::read(socket, buffer, response);
  CHECK(response[http::field::cache_control] == "no-store");
  return response.result_int();
}

} // namespace

TEST_CASE(
    "Provider sign-in checks the loopback callback and encrypts credentials",
    "[provider-session]"
) {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  std::mutex token_mutex;
  std::string signed_token;
  const OAuthClient client([&](const auto&, const auto& body) -> OAuthHttpResponse {
    if (!body) return {200, holder::test::chadjeopardy::issuer_keys()};
    std::lock_guard lock(token_mutex);
    return {
        200,
        nlohmann::json{
            {"access_token", "test-access-credential"},
            {"refresh_token", "test-refresh-credential"},
            {"id_token", signed_token},
            {"scope", kPlanScope},
            {"expires_in", 600},
            {"token_type", "Bearer"},
        }
            .dump()
    };
  });
  std::string host;
  {
    SessionManager manager({temp.path, *secrets}, client);
    const auto started = manager.start();
    const auto params = auth_parameters(started);
    host = params.at("ext_agent_host_id");
    REQUIRE(host.starts_with("urn:uuid:"));
    {
      std::lock_guard lock(token_mutex);
      signed_token =
          holder::test::chadjeopardy::signed_id_token(kClient, params.at("nonce"), kSubject);
    }
    const auto& redirect = params.at("redirect_uri");
    CHECK(request_callback(redirect, "state=wrong&code=bad") == 400);
    CHECK(manager.progress(started.id)->status == SignInStatus::Pending);
    CHECK(
        request_callback(
            redirect,
            "state=" + params.at("state") + "&code=ok&client_id=" + kClient
        ) == 200
    );
    const auto progress = manager.progress(started.id);
    REQUIRE(progress);
    CHECK(progress->status == SignInStatus::Connected);
    CHECK(progress->authorization_url.empty());
    CHECK(manager.access_token() == "test-access-credential");

    const auto duplicate = manager.start();
    const auto duplicate_params = auth_parameters(duplicate);
    {
      std::lock_guard lock(token_mutex);
      signed_token = holder::test::chadjeopardy::signed_id_token(
          kClient,
          duplicate_params.at("nonce"),
          "different-subject"
      );
    }
    CHECK(
        request_callback(
            duplicate_params.at("redirect_uri"),
            "state=" + duplicate_params.at("state") + "&code=ok&client_id=" + kClient
        ) == 400
    );
    CHECK(manager.progress(duplicate.id)->status == SignInStatus::Failed);
    CHECK(SessionStore(temp.path, *secrets).load()->accounts[0].registration.subject == kSubject);
  }
  const auto encrypted = holder::core::RealFs{}.read_file(temp.path / "chadjeopardy-sessions.enc");
  CHECK(encrypted.find("test-access-credential") == encrypted.npos);
  CHECK(encrypted.find("account@example.test") == encrypted.npos);
  SessionManager restarted({temp.path, *secrets}, client);
  const auto accounts = restarted.accounts();
  REQUIRE(accounts.size() == 1);
  CHECK(accounts[0].active);
  CHECK(accounts[0].email == "account@example.test");
  const auto reconnect = restarted.start(std::string(kClient));
  const auto params = auth_parameters(reconnect);
  CHECK(params.at("ext_agent_host_id") == host);
  CHECK(params.at("client_id") == kClient);
  CHECK_FALSE(params.contains("prompt"));
  CHECK(restarted.start(std::string(kClient)).id == reconnect.id);
  CHECK_THROWS_AS(restarted.start(), SignInAlreadyPending);
  CHECK_THROWS_AS(restarted.start(std::string(kClient), true), SignInAlreadyPending);
  CHECK(restarted.cancel(reconnect.id));
  CHECK(restarted.progress(reconnect.id)->status == SignInStatus::Cancelled);
  const auto consent = restarted.start(std::string(kClient), true);
  CHECK(auth_parameters(consent).at("prompt") == "consent");
  CHECK(restarted.cancel(consent.id));
}

TEST_CASE(
    "Rotating credentials are saved together and revoked on disconnect",
    "[provider-session]"
) {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  SessionStore store(temp.path, *secrets);
  store.save(
      {"urn:uuid:test",
       kClient,
       {{{kClient, kSubject},
         "account@example.test",
         {"old-access", "old-refresh", "verified-id", kPlanScope, 600},
         holder::api::support::now_epoch_seconds() - 1}}}
  );
  const bool offline = GENERATE(false, true);
  int refreshes = 0;
  const OAuthClient client([&](const auto& url, const auto& body) -> OAuthHttpResponse {
    REQUIRE(body.has_value());
    if (url.ends_with("/revoke")) {
      CHECK(body->find("token=new-refresh") != body->npos);
      return {offline ? 503 : 200, {}};
    }
    ++refreshes;
    CHECK(body->find("refresh_token=old-refresh") != body->npos);
    return {
        200,
        R"({"access_token":"new-access","refresh_token":"new-refresh","expires_in":600,"token_type":"Bearer"})"
    };
  });
  SessionManager manager({temp.path, *secrets}, client);
  CHECK(manager.access_token() == "new-access");
  CHECK(manager.access_token() == "new-access");
  CHECK(refreshes == 1);
  REQUIRE(store.load());
  CHECK(store.load()->accounts[0].tokens.refresh_token == "new-refresh");
  CHECK(
      manager.disconnect(kClient) ==
      (offline ? DisconnectResult::RevocationUnconfirmed : DisconnectResult::Revoked)
  );
  CHECK(manager.accounts().empty());
  CHECK(store.load()->accounts.empty());
}

TEST_CASE("Only a confirmed rejected refresh requires signing in again", "[provider-session]") {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  SessionStore store(temp.path, *secrets);
  store.save(
      {"urn:uuid:test",
       kClient,
       {{{kClient, kSubject},
         "account@example.test",
         {"old-access", "old-refresh", "verified-id", kPlanScope, 600},
         1}}}
  );
  int requests = 0;
  const OAuthClient client([&](const auto&, const auto&) -> OAuthHttpResponse {
    if (++requests == 1) return {503, {}};
    return {400, R"({"error":"invalid_grant"})"};
  });
  SessionManager manager({temp.path, *secrets}, client);
  CHECK_THROWS_AS(manager.authorization(), OAuthError);
  CHECK_FALSE(manager.accounts().at(0).needs_sign_in);
  CHECK(store.load()->accounts.at(0).tokens.refresh_token == "old-refresh");
  CHECK_THROWS_AS(manager.authorization(), OAuthError);
  CHECK(manager.accounts().at(0).needs_sign_in);
  CHECK(store.load()->accounts.at(0).tokens.refresh_token.empty());
  SessionManager restarted({temp.path, *secrets}, client);
  CHECK(restarted.accounts().at(0).needs_sign_in);
  CHECK(restarted.accounts().at(0).client_id == kClient);
  CHECK_THROWS_AS(restarted.authorization(), OAuthError);
  CHECK(requests == 2);
}

TEST_CASE("Cancelling during code exchange revokes the discarded grant", "[provider-session]") {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  std::promise<void> exchanging;
  std::promise<std::string> token;
  auto signed_token = token.get_future();
  bool revoked = false;
  const OAuthClient client([&](const auto& url, const auto& body) -> OAuthHttpResponse {
    if (!body) return {200, holder::test::chadjeopardy::issuer_keys()};
    if (url.ends_with("/revoke")) {
      CHECK(body->find("token=issued-refresh") != body->npos);
      revoked = true;
      return {200, {}};
    }
    exchanging.set_value();
    return {
        200,
        nlohmann::json{
            {"access_token", "issued-access"},
            {"refresh_token", "issued-refresh"},
            {"id_token", signed_token.get()},
            {"scope", kPlanScope},
            {"expires_in", 600},
            {"token_type", "Bearer"},
        }
            .dump()
    };
  });
  {
    SessionManager manager({temp.path, *secrets}, client);
    const auto started = manager.start();
    const auto params = auth_parameters(started);
    auto callback = std::async(std::launch::async, [&] {
      return request_callback(
          params.at("redirect_uri"),
          "state=" + params.at("state") + "&code=ok&client_id=" + kClient
      );
    });
    const auto began = exchanging.get_future().wait_for(std::chrono::seconds(5));
    const bool cancelled = manager.cancel(started.id);
    token.set_value(
        holder::test::chadjeopardy::signed_id_token(kClient, params.at("nonce"), kSubject)
    );
    CHECK(began == std::future_status::ready);
    CHECK(cancelled);
    CHECK(callback.get() == 400);
    CHECK(manager.accounts().empty());
  }
  CHECK(revoked);
}

TEST_CASE("Model discovery retries a confirmed unauthorized response once", "[provider-session]") {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  SessionStore store(temp.path, *secrets);
  store.save(
      {"urn:uuid:test",
       kClient,
       {{{kClient, kSubject},
         {},
         {"old-access", "old-refresh", "verified-id", kPlanScope, 600},
         holder::api::support::now_epoch_seconds() + 600}}}
  );
  int refreshes = 0;
  const OAuthClient client([&](const auto&, const auto&) -> OAuthHttpResponse {
    ++refreshes;
    return {
        200,
        R"({"access_token":"new-access","refresh_token":"new-refresh","expires_in":600,"token_type":"Bearer"})"
    };
  });
  int requests = 0;
  const bool unauthorized = GENERATE(false, true);
  const PlanClient plan([&](const auto&,
                            const auto& token,
                            const auto&,
                            const auto& receive,
                            const auto*,
                            const auto&) {
    if (++requests == 1) {
      CHECK(token == "old-access");
      return unauthorized ? 401 : 503;
    }
    CHECK(token == "new-access");
    receive(200, R"({"models":[{"visibility":"list","slug":"model","display_name":"Model"}]})");
    return 200;
  });
  SessionManager manager({temp.path, *secrets}, client, plan);
  auto authorization = manager.authorization();
  if (unauthorized) {
    CHECK(manager.plan_models(authorization).at(0).id == "model");
    CHECK(authorization.access_token == "new-access");
    CHECK(refreshes == 1);
    CHECK(requests == 2);
  } else {
    CHECK_THROWS_AS(manager.plan_models(authorization), PlanError);
    CHECK(refreshes == 0);
    CHECK(requests == 1);
  }
}

TEST_CASE(
    "Recovering unreadable sign-in storage requires an explicit request",
    "[provider-session]"
) {
  TempDirectory temp;
  auto original_secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  SessionStore(temp.path, *original_secrets).save({"urn:uuid:original", {}, {}});
  const auto path = temp.path / "chadjeopardy-sessions.enc";
  const auto original = holder::core::RealFs{}.read_file(path);
  TempDirectory missing_key;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(missing_key.path);
  SessionManager manager({temp.path, *secrets});
  CHECK_THROWS_AS(manager.start(), UnreadableSessionStore);
  CHECK(holder::core::RealFs{}.read_file(path) == original);
  const auto started = manager.start(std::nullopt, false, true);
  CHECK(auth_parameters(started).at("ext_agent_host_id") != "urn:uuid:original");
  CHECK(manager.cancel(started.id));
  int backups = 0;
  for (const auto& entry : std::filesystem::directory_iterator(temp.path)) {
    if (entry.path().filename().string().starts_with("chadjeopardy-sessions.enc.unreadable-")) {
      CHECK(holder::core::RealFs{}.read_file(entry.path()) == original);
      ++backups;
    }
  }
  CHECK(backups == 1);
}

TEST_CASE("An additional sign-in protects the current plan and its grant", "[provider-session]") {
  TempDirectory temp;
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(temp.path);
  SessionStore store(temp.path, *secrets);
  store.save(
      {"urn:uuid:test",
       kClient,
       {{{kClient, kSubject},
         {},
         {"working-access", "working-refresh", "verified-id", kPlanScope, 600},
         holder::api::support::now_epoch_seconds() + 600}}}
  );
  std::mutex mutex;
  nlohmann::json grant;
  bool keys_unavailable = false;
  std::string revoked;
  const OAuthClient client([&](const auto& url, const auto& body) -> OAuthHttpResponse {
    std::lock_guard lock(mutex);
    if (!body) {
      return keys_unavailable ? OAuthHttpResponse{503, {}}
                              : OAuthHttpResponse{200, holder::test::chadjeopardy::issuer_keys()};
    }
    if (url.ends_with("/revoke")) {
      revoked = *body;
      return {200, {}};
    }
    return {200, grant.dump()};
  });
  SessionManager manager({temp.path, *secrets}, client);

  SECTION("Declining consent saves the second identity and keeps the first plan active") {
    constexpr char second_client[] = "oaiapp_second";
    const auto started = manager.start();
    const auto params = auth_parameters(started);
    {
      std::lock_guard lock(mutex);
      grant = {
          {"id_token",
           holder::test::chadjeopardy::signed_id_token(
               second_client,
               params.at("nonce"),
               "second-subject"
           )}
      };
    }
    CHECK(
        request_callback(
            params.at("redirect_uri"),
            "state=" + params.at("state") + "&code=ok&client_id=" + second_client
        ) == 200
    );
    const auto accounts = manager.accounts();
    REQUIRE(accounts.size() == 2);
    CHECK(accounts[0].active);
    CHECK(accounts[1].client_id == second_client);
    CHECK_FALSE(accounts[1].active);
    CHECK_FALSE(accounts[1].allows_plan_use);
    CHECK(manager.authorization().access_token == "working-access");
  }

  SECTION("A second connection for the same person is kept, and they are told") {
    // It may be for another workspace, which nothing in the token says.
    constexpr char second_client[] = "oaiapp_second";
    const bool plan_granted = GENERATE(false, true);
    const auto started = manager.start();
    const auto params = auth_parameters(started);
    {
      std::lock_guard lock(mutex);
      grant = {
          {"access_token", "second-access"},
          {"refresh_token", "second-refresh"},
          {"id_token",
           holder::test::chadjeopardy::signed_id_token(second_client, params.at("nonce"), kSubject)
          },
          {"scope", plan_granted ? kPlanScope : "openid"},
          {"expires_in", 600},
          {"token_type", "Bearer"},
      };
    }
    CHECK(
        request_callback(
            params.at("redirect_uri"),
            "state=" + params.at("state") + "&code=ok&client_id=" + second_client
        ) == 200
    );
    const auto message = manager.progress(started.id)->message;
    CHECK(message.find("You already had a connection here.") != message.npos);
    CHECK((message.find("not granted") != message.npos) == !plan_granted);
    const auto accounts = manager.accounts();
    REQUIRE(accounts.size() == 2);
    CHECK(accounts[plan_granted ? 1 : 0].active);
    CHECK(store.load()->accounts.at(0).tokens.refresh_token == "working-refresh");
    std::lock_guard lock(mutex);
    CHECK(revoked.empty());
  }

  SECTION("Declining consent for a working account keeps its sign-in") {
    const auto started = manager.start(std::string(kClient));
    const auto params = auth_parameters(started);
    {
      std::lock_guard lock(mutex);
      grant = {
          {"id_token",
           holder::test::chadjeopardy::signed_id_token(kClient, params.at("nonce"), kSubject)}
      };
    }
    CHECK(
        request_callback(params.at("redirect_uri"), "state=" + params.at("state") + "&code=ok") ==
        200
    );
    const auto progress = manager.progress(started.id);
    CHECK(progress->status == SignInStatus::Connected);
    CHECK(progress->message.find("not granted") != progress->message.npos);
    CHECK(manager.authorization().access_token == "working-access");
    CHECK(store.load()->accounts.at(0).tokens.refresh_token == "working-refresh");
    std::lock_guard lock(mutex);
    CHECK(revoked.empty());
  }

  SECTION("Recovery works when the key disappears after the accounts were read") {
    REQUIRE(manager.accounts().size() == 1);
    secrets->remove("holder.ai_provider_sessions", "chadjeopardy");
    CHECK_THROWS_AS(manager.start(), UnreadableSessionStore);
    const auto started = manager.start(std::nullopt, false, true);
    CHECK(manager.cancel(started.id));
    // The accounts were still in memory, so they are saved again under a new key.
    CHECK(manager.authorization().access_token == "working-access");
    CHECK(store.load()->accounts.size() == 1);
  }

  SECTION("A failed identity check discards the newly issued grant") {
    const std::string_view failure =
        GENERATE("wrong subject", "invalid token", "missing token", "unavailable keys");
    const bool same_token = GENERATE(false, true);
    CAPTURE(failure, same_token);
    const auto started = manager.start(std::string(kClient));
    const auto params = auth_parameters(started);
    {
      std::lock_guard lock(mutex);
      keys_unavailable = failure == "unavailable keys";
      grant = {
          {"access_token", "issued-access"},
          {"refresh_token", same_token ? "working-refresh" : "issued-refresh"},
          {"id_token",
           failure == "invalid token" ? "invalid-token"
                                      : holder::test::chadjeopardy::signed_id_token(
                                            kClient,
                                            params.at("nonce"),
                                            "different-subject"
                                        )},
          {"scope", kPlanScope},
          {"expires_in", 600},
          {"token_type", "Bearer"},
      };
      if (failure == "missing token") grant.erase("id_token");
    }
    CHECK(
        request_callback(params.at("redirect_uri"), "state=" + params.at("state") + "&code=ok") ==
        400
    );
    REQUIRE(manager.progress(started.id)->status == SignInStatus::Failed);
    CHECK(manager.authorization().access_token == "working-access");
    std::lock_guard lock(mutex);
    if (same_token) {
      CHECK(revoked.empty());
    } else {
      CHECK(revoked.find("token=issued-refresh") != revoked.npos);
    }
  }
}
