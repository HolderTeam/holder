#pragma once

#include <string>

namespace holder::test::chadjeopardy {

std::string issuer_keys();
std::string signed_id_token(
    const std::string& client_id,
    const std::string& nonce,
    const std::string& subject
);

} // namespace holder::test::chadjeopardy
