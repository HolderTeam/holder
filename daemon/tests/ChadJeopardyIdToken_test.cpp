#include "ChadJeopardyTestTokens.h"
#include "auth/chadjeopardy/IdToken.h"

#include <catch2/catch_test_macros.hpp>
#include <jwt-cpp/traits/nlohmann-json/defaults.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace {

using holder::auth::chadjeopardy::verify_id_token;
using namespace std::chrono_literals;

const nlohmann::json kSigningKey{
    {"kid", "test-key"},
    {"kty", "RSA"},
    {"alg", "RS256"},
    {"use", "sig"},
    {"n",
     "u0SVlMFsG_ZRxGESM-DENqfLS0bF8iFDIdbl6B3PKD85yGG6zELIphtfJi-rx1HZJ40D4olwLH0neg-xsY"
     "D1ejEMpBaKC2U8BQ5I2gPbIBw4Vv8SKzroFcH_xA0EWSBDjXXTtWDEReM-DwH4Oyv0KLI8QF_H-q9aM27"
     "JZ2uXnjGOJM-Uy-aaapp6m8747HoQQI_fz7FCT3quR1K3r_0wb778X5Ch1-yvVKj2-tC4ooAQT2upt1QMwZ"
     "89cOIBpLe6naVMouuJxcEfcQz9k1p30yyfV4XuepEx9I35-GjsRVVmJe73hnbjK8DRa3WBiCE1h0pZJt"
     "_8i5amq_SbHypksQ"},
    {"e", "AQAB"}
};

std::string jwks(nlohmann::json keys = nlohmann::json::array({kSigningKey})) {
  return nlohmann::json{{"keys", std::move(keys)}}.dump();
}

auto claims() {
  return jwt::create()
      .set_key_id("test-key")
      .set_issuer("https://auth.openai.com")
      .set_audience("oaiapp_holder_test")
      .set_subject("verified-account")
      .set_payload_claim("nonce", jwt::claim(std::string("expected-nonce")))
      .set_payload_claim("email", jwt::claim(std::string("account@example.test")));
}

std::string sign(const jwt::builder<jwt::default_clock, jwt::traits::nlohmann_json>& token) {
  const auto path = std::filesystem::path(__FILE__).parent_path() / "fixtures/storage-test-key.pem";
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.is_open());
  const std::string private_key{std::istreambuf_iterator<char>(file), {}};
  return token.sign(jwt::algorithm::rs256("", private_key));
}

} // namespace

namespace holder::test::chadjeopardy {

std::string issuer_keys() { return jwks(); }

std::string signed_id_token(
    const std::string& client_id,
    const std::string& nonce,
    const std::string& subject
) {
  return sign(claims()
                  .set_audience(client_id)
                  .set_subject(subject)
                  .set_payload_claim("nonce", jwt::claim(nonce))
                  .set_expires_at(jwt::default_clock{}.now() + 5min));
}

} // namespace holder::test::chadjeopardy

TEST_CASE("ChadJeopardy ID token validates against the issuer's RSA JWK", "[chadjeopardy-auth]") {
  const auto token = sign(claims().set_expires_at(jwt::default_clock{}.now() + 5min));
  const auto identity = verify_id_token(token, jwks(), "oaiapp_holder_test", "expected-nonce");
  CHECK(identity.subject == "verified-account");
  CHECK(identity.email == "account@example.test");
}

TEST_CASE("ChadJeopardy ID token rejects invalid sign-in context", "[chadjeopardy-auth]") {
  const auto expiry = jwt::default_clock{}.now() + 5min;
  const auto token = sign(claims().set_expires_at(expiry));
  const auto wrong_issuer = sign(claims().set_expires_at(expiry).set_issuer("https://other.test"));
  const auto expired = sign(claims().set_expires_at(jwt::default_clock{}.now() - 5min));
  const auto no_expiry = sign(claims());
  const auto wrong_party = sign(claims().set_expires_at(expiry).set_payload_claim(
      "azp",
      jwt::claim(std::string("oaiapp_other"))
  ));
  CHECK_THROWS_AS(
      verify_id_token(token, jwks(), "oaiapp_other", "expected-nonce"),
      std::runtime_error
  );
  CHECK_THROWS_AS(
      verify_id_token(token, jwks(), "oaiapp_holder_test", "wrong-nonce"),
      std::runtime_error
  );
  for (const auto& invalid : {wrong_issuer, expired, no_expiry, wrong_party}) {
    CHECK_THROWS_AS(
        verify_id_token(invalid, jwks(), "oaiapp_holder_test", "expected-nonce"),
        std::runtime_error
    );
  }
}

TEST_CASE(
    "ChadJeopardy ID token allows small clock skew before validity only",
    "[chadjeopardy-auth]"
) {
  const auto now = jwt::default_clock{}.now();
  const auto verify = [&](const auto& token) {
    return verify_id_token(token, jwks(), "oaiapp_holder_test", "expected-nonce");
  };
  const auto nearly_valid = sign(
      claims().set_expires_at(now + 5min).set_issued_at(now + 2s).set_not_before(now + 2s)
  );
  CHECK(verify(nearly_valid).subject == "verified-account");
  CHECK_THROWS_AS(verify(sign(claims().set_expires_at(now - 2s))), std::runtime_error);
  CHECK_THROWS_AS(
      verify(sign(claims().set_expires_at(now + 5min).set_issued_at(now + 2min))),
      std::runtime_error
  );
  CHECK_THROWS_AS(
      verify(sign(claims().set_expires_at(now + 5min).set_not_before(now + 2min))),
      std::runtime_error
  );
}

TEST_CASE("ChadJeopardy ID token rejects untrusted keys and signatures", "[chadjeopardy-auth]") {
  const auto token = sign(claims().set_expires_at(jwt::default_clock{}.now() + 5min));
  auto corrupted = token;
  const auto signature = token.rfind('.') + 1;
  corrupted.at(signature) = token.at(signature) == 'A' ? 'B' : 'A';
  const auto unsigned_token =
      claims().set_expires_at(jwt::default_clock{}.now() + 5min).sign(jwt::algorithm::none());
  const auto missing_key = jwks(nlohmann::json::array());
  const auto duplicate_key = jwks(nlohmann::json::array({kSigningKey, kSigningKey}));
  for (const auto& key_set : {missing_key, duplicate_key}) {
    CHECK_THROWS_AS(
        verify_id_token(token, key_set, "oaiapp_holder_test", "expected-nonce"),
        std::runtime_error
    );
  }
  for (const auto& invalid : {corrupted, unsigned_token}) {
    CHECK_THROWS_AS(
        verify_id_token(invalid, jwks(), "oaiapp_holder_test", "expected-nonce"),
        std::runtime_error
    );
  }
}
