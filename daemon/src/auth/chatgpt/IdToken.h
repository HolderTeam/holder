#pragma once

#include <string>

namespace holder::auth::chatgpt {

struct AccountIdentity {
  std::string subject;
  std::string email;
};

// The key set must come from OpenAI's issuer over verified HTTPS.
// Throws std::runtime_error if the token cannot be verified.
AccountIdentity verify_id_token(
    const std::string& id_token,
    const std::string& issuer_jwks,
    const std::string& client_id,
    const std::string& nonce
);

} // namespace holder::auth::chatgpt
