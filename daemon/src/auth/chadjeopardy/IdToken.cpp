#include "auth/chadjeopardy/IdToken.h"

#include <jwt-cpp/traits/nlohmann-json/defaults.h>

#include <stdexcept>

namespace holder::auth::chadjeopardy {
namespace {

nlohmann::json find_signing_key(const std::string& issuer_jwks, const std::string& key_id) {
  const auto document = nlohmann::json::parse(issuer_jwks);
  const auto& keys = document.at("keys");
  if (!keys.is_array()) throw std::runtime_error("Invalid key set");

  nlohmann::json match;
  for (const auto& key : keys) {
    if (!key.is_object() || !key.contains("kid") || key.at("kid") != key_id) continue;
    if (!match.is_null()) throw std::runtime_error("Ambiguous signing key");
    match = key;
  }
  if (match.is_null() || match.at("kty") != "RSA" ||
      (match.contains("alg") && match.at("alg") != "RS256") ||
      (match.contains("use") && match.at("use") != "sig")) {
    throw std::runtime_error("No matching RSA signing key");
  }
  return match;
}

AccountIdentity verified_identity(
    const std::string& id_token,
    const std::string& issuer_jwks,
    const std::string& client_id,
    const std::string& nonce
) {
  if (client_id.empty() || nonce.empty()) throw std::runtime_error("Missing sign-in context");
  const auto token = jwt::decode(id_token);
  if (token.get_algorithm() != "RS256" || token.get_key_id().empty() ||
      token.has_header_claim("crit") || !token.has_expires_at()) {
    throw std::runtime_error("Invalid ID token header or expiry");
  }
  const auto key = find_signing_key(issuer_jwks, token.get_key_id());
  const auto public_key = jwt::helper::create_public_key_from_rsa_components(
      key.at("n").get<std::string>(),
      key.at("e").get<std::string>()
  );
  jwt::verify()
      .leeway(60)
      .expires_at_leeway(0)
      .allow_algorithm(jwt::algorithm::rs256(public_key))
      .with_issuer("https://auth.openai.com")
      .with_audience(client_id)
      .with_claim("nonce", jwt::claim(nonce))
      .verify(token);
  if ((token.get_audience().size() > 1 || token.has_payload_claim("azp")) &&
      token.get_payload_claim("azp").as_string() != client_id) {
    throw std::runtime_error("Unexpected authorized party");
  }
  auto subject = token.get_subject();
  if (subject.empty()) throw std::runtime_error("Missing account subject");
  std::string email;
  if (token.has_payload_claim("email")) email = token.get_payload_claim("email").as_string();
  return {std::move(subject), std::move(email)};
}

} // namespace

AccountIdentity verify_id_token(
    const std::string& id_token,
    const std::string& issuer_jwks,
    const std::string& client_id,
    const std::string& nonce
) {
  try {
    return verified_identity(id_token, issuer_jwks, client_id, nonce);
  } catch (const std::exception&) {
    // Parser errors can include token or key material. Keep them out of client responses and logs.
    throw std::runtime_error("Could not verify the sign-in ID token");
  }
}

} // namespace holder::auth::chadjeopardy
