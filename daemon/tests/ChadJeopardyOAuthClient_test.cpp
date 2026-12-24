#include "ChadJeopardyTestTokens.h"
#include "auth/chadjeopardy/OAuthClient.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <string_view>

namespace {

using namespace holder::auth::chadjeopardy;
using holder::test::chadjeopardy::issuer_keys;
using holder::test::chadjeopardy::signed_id_token;

const std::string kHost = "urn:uuid:ec523905-f40e-456c-bdc0-e98de17a9537";
const std::string kClient = "oaiapp_holder_test";
const std::string kSubject = "verified-subject";
const std::string kScope = "openid offline_access resource.invoke chatgpt.tokens.use.direct";

bool has_text(std::string_view text, std::string_view expected) {
  return text.find(expected) != std::string_view::npos;
}

nlohmann::json grant(std::string access_token = "access", std::string refresh_token = "refresh") {
  return {
      {"access_token", std::move(access_token)},
      {"refresh_token", std::move(refresh_token)},
      {"scope", kScope},
      {"expires_in", 3600},
      {"token_type", "Bearer"}
  };
}

} // namespace

TEST_CASE(
    "ChadJeopardy OAuth begins with an isolated loopback sign-in attempt",
    "[chadjeopardy-oauth]"
) {
  const auto attempt = OAuthClient::begin(1455, kHost);
  const auto other = OAuthClient::begin(1455, kHost);
  CHECK(attempt.redirect_uri == "http://127.0.0.1:1455/auth/callback");
  CHECK(attempt.state != other.state);
  CHECK(attempt.nonce != attempt.state);
  CHECK(attempt.nonce != other.nonce);
  CHECK(attempt.code_verifier != other.code_verifier);
  CHECK(attempt.authorization_url.starts_with("https://auth.openai.com/api/accounts/authorize?"));
  CHECK(has_text(attempt.authorization_url, "client_id=dynamic_agent_client"));
  CHECK(has_text(attempt.authorization_url, "agent_name_hint=Holder"));
  CHECK(has_text(attempt.authorization_url, "ext_agent_host_id=urn%3Auuid%3A"));
  CHECK(has_text(
      attempt.authorization_url,
      "redirect_uri=http%3A%2F%2F127.0.0.1%3A1455%2Fauth%2Fcallback"
  ));
  CHECK(has_text(attempt.authorization_url, "code_challenge_method=S256"));
  CHECK_FALSE(has_text(attempt.authorization_url, attempt.code_verifier));

  const auto returning = OAuthClient::begin(1456, kHost, Registration{kClient, kSubject});
  CHECK(has_text(returning.authorization_url, "client_id=" + kClient));
  CHECK_FALSE(has_text(returning.authorization_url, "agent_name_hint"));
  const auto retry = OAuthClient::retry_registration(1456, kHost, kClient);
  CHECK(has_text(retry.authorization_url, "client_id=" + kClient));
  CHECK(retry.code_verifier != attempt.code_verifier);
  CHECK(retry.expected_subject.empty());
  CHECK_THROWS_AS(OAuthClient::begin(0, kHost), std::invalid_argument);
}

TEST_CASE(
    "ChadJeopardy OAuth uses the issued client and validates the granted identity",
    "[chadjeopardy-oauth]"
) {
  const auto attempt = OAuthClient::begin(1455, kHost);
  auto token_response = grant();
  token_response["id_token"] = signed_id_token(kClient, attempt.nonce, kSubject);
  const OAuthClient client([&](const auto& url, const auto& body) -> OAuthHttpResponse {
    if (!body) {
      CHECK(url == "https://auth.openai.com/.well-known/jwks.json");
      return {200, issuer_keys()};
    }
    CHECK(url == "https://auth.openai.com/api/accounts/oauth/token");
    CHECK(has_text(*body, "client_id=" + kClient));
    CHECK(has_text(*body, "code=a%2Bb%26c"));
    CHECK(has_text(*body, "code_verifier=" + attempt.code_verifier));
    CHECK(has_text(*body, "redirect_uri=http%3A%2F%2F127.0.0.1%3A1455%2Fauth%2Fcallback"));
    CHECK(has_text(*body, "resource=https%3A%2F%2Fapi.openai.com%2Fv1"));
    CHECK_FALSE(has_text(*body, "client_secret"));
    return {200, token_response.dump()};
  });
  const AuthorizationCallback callback{attempt.state, "a+b&c", kClient, {}};
  const auto signed_in = client.exchange(attempt, callback);
  CHECK(signed_in.registration.client_id == kClient);
  CHECK(signed_in.registration.subject == kSubject);
  CHECK(signed_in.tokens.allows_plan_use());

  token_response["scope"] = "openid offline_access chatgpt.tokens.use.direct.extra";
  CHECK_FALSE(client.exchange(attempt, callback).tokens.allows_plan_use());
  token_response = {{"id_token", signed_id_token(kClient, attempt.nonce, kSubject)}};
  const auto identity_only = client.exchange(attempt, callback);
  CHECK(identity_only.registration.subject == kSubject);
  CHECK_FALSE(identity_only.tokens.allows_plan_use());

  const auto returning = OAuthClient::begin(1455, kHost, Registration{kClient, "other-account"});
  token_response["scope"] = kScope;
  token_response["id_token"] = signed_id_token(kClient, returning.nonce, kSubject);
  const OAuthClient wrong_account([&](const auto&, const auto& body) -> OAuthHttpResponse {
    return {200, body ? token_response.dump() : issuer_keys()};
  });
  CHECK_THROWS_AS(wrong_account.exchange(returning, {returning.state, "code", {}, {}}), OAuthError);
}

TEST_CASE(
    "ChadJeopardy OAuth rejects invalid callbacks before sending credentials",
    "[chadjeopardy-oauth]"
) {
  const auto attempt = OAuthClient::begin(1455, kHost);
  const OAuthClient client([](const auto&, const auto&) -> OAuthHttpResponse {
    FAIL("Invalid callback attempted a network request");
    return {};
  });
  CHECK_THROWS_AS(client.exchange(attempt, {"wrong-state", "code", kClient, {}}), OAuthError);
  CHECK_THROWS_AS(client.exchange(attempt, {attempt.state, "code", {}, {}}), OAuthError);
  try {
    (void)client.exchange(attempt, {attempt.state, {}, {}, "access_denied"});
    FAIL("Expected cancellation");
  } catch (const OAuthError& error) {
    CHECK(error.code() == OAuthErrorCode::Cancelled);
  }
}

TEST_CASE(
    "ChadJeopardy OAuth refresh preserves grant details and returns rotating credentials",
    "[chadjeopardy-oauth]"
) {
  const Tokens current{"old-access", "old+refresh", "verified-id", kScope, 3600};
  auto response = grant("fresh-access", "rotated-refresh");
  response.erase("scope");
  response["id_token"] = "unverified-replacement";
  const OAuthClient client([&](const auto& url, const auto& body) -> OAuthHttpResponse {
    CHECK(url == "https://auth.openai.com/api/accounts/oauth/token");
    REQUIRE(body.has_value());
    CHECK(has_text(*body, "grant_type=refresh_token"));
    CHECK(has_text(*body, "client_id=" + kClient));
    CHECK(has_text(*body, "refresh_token=old%2Brefresh"));
    CHECK_FALSE(has_text(*body, "scope="));
    return {200, response.dump()};
  });
  const auto refreshed = client.refresh(kClient, current);
  CHECK(refreshed.access_token == "fresh-access");
  CHECK(refreshed.refresh_token == "rotated-refresh");
  CHECK(refreshed.id_token == "verified-id");
  CHECK(refreshed.allows_plan_use());
  response["scope"] = "openid";
  CHECK_FALSE(client.refresh(kClient, current).allows_plan_use());
  response["access_token"] = "invalid\r\nheader";
  CHECK_THROWS_AS(client.refresh(kClient, current), OAuthError);
  response["access_token"] = "fresh-access";
  response["expires_in"] = 0;
  CHECK_THROWS_AS(client.refresh(kClient, current), OAuthError);
  CHECK_THROWS_AS(client.refresh("dynamic_agent_client", current), std::invalid_argument);
}

TEST_CASE(
    "ChadJeopardy OAuth revokes the renewable session without logging provider errors",
    "[chadjeopardy-oauth]"
) {
  const OAuthClient client([](const auto& url, const auto& body) -> OAuthHttpResponse {
    CHECK(url == "https://auth.openai.com/api/accounts/oauth/revoke");
    REQUIRE(body.has_value());
    CHECK(has_text(*body, "client_id=" + kClient));
    CHECK(has_text(*body, "token=refresh%2Btoken"));
    CHECK(has_text(*body, "token_type_hint=refresh_token"));
    return {200, {}};
  });
  CHECK_NOTHROW(client.revoke(kClient, "refresh+token"));

  const OAuthClient rejected([](const auto&, const auto&) -> OAuthHttpResponse {
    return {400, R"({"error":"invalid_grant","error_description":"never-log-this"})"};
  });
  try {
    (void)rejected.refresh(kClient, {"access", "refresh", "id", kScope, 3600});
    FAIL("Expected invalid_grant");
  } catch (const OAuthError& error) {
    CHECK(error.code() == OAuthErrorCode::GrantRejected);
    CHECK_FALSE(has_text(std::string(error.what()), "never-log-this"));
  }
}
