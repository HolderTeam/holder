#pragma once

#include <string>
#include <utility>
#include <vector>

namespace holder::auth::oauth {

struct PkceChallenge {
  std::string code_verifier;
  std::string code_challenge;
};

PkceChallenge generate_pkce_challenge();
std::string generate_state();
std::string form_encode(const std::vector<std::pair<std::string, std::string>>& fields);

} // namespace holder::auth::oauth
