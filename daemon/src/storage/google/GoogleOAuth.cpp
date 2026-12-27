#include "storage/google/GoogleOAuth.h"
#include "storage/StallLimitedStream.h"
#include "storage/google/GoogleNetwork.h"

#include "resource/StorageProvider.h"

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <nlohmann/json.hpp>
#include <openssl/ssl.h>

#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace holder::storage::google {
namespace {

using holder::resource::StorageError;
using holder::resource::StorageErrorCode;

using holder::auth::oauth::form_encode;

// POSTs application/x-www-form-urlencoded to a fixed host. Same request/response shape
// as CloudClient.cpp's https_post_json, deliberately duplicated rather than shared --
// storage-provider code in this codebase is independently written per provider by
// design, and this needs a different content type
// and body serialization than that helper provides anyway.
// Host, target and body are all strings, named as such at every call.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
bool https_post_form(
    const std::string& host,
    const std::string& target,
    const std::string& form_body,
    int* out_status,
    std::string* out_body,
    std::string* error
) {
  // NOLINTEND(bugprone-easily-swappable-parameters)
  namespace http = boost::beast::http;
  namespace ssl = boost::asio::ssl;
  using tcp = boost::asio::ip::tcp;

  try {
    boost::asio::io_context ioc;
    ssl::context ctx(ssl::context::tls_client);
    ctx.set_default_verify_paths();

    tcp::resolver resolver(ioc);
    const auto endpoints = resolve_google_endpoint(resolver, host);

    boost::beast::ssl_stream<StallLimitedStream> stream(StallLimitedStream(ioc, kStallLimit), ctx);
    if (!SSL_set_tlsext_host_name(
            stream.native_handle(),
            host.c_str()
        )) { // LCOV_EXCL_LINE: valid parsed host and live SSL handle.
      if (error) *error = "failed to set tls host name"; // LCOV_EXCL_LINE
      return false; // LCOV_EXCL_LINE
    }
    boost::beast::get_lowest_layer(stream).connect(endpoints);
    stream.set_verify_mode(ssl::verify_peer);
    stream.set_verify_callback(ssl::host_name_verification(host));
    stream.handshake(ssl::stream_base::client);

    http::request<http::string_body> req{http::verb::post, target, 11};
    req.set(http::field::host, host);
    req.set(http::field::user_agent, "holder/google-drive");
    req.set(http::field::content_type, "application/x-www-form-urlencoded");
    req.body() = form_body;
    req.prepare_payload();

    http::write(stream, req);

    boost::beast::flat_buffer buffer;
    http::response<http::string_body> res;
    http::read(stream, buffer, res);

    boost::system::error_code ec;
    // The answer is here already: don't wait long for a goodbye.
    boost::beast::get_lowest_layer(stream).set_limit(std::chrono::seconds(5));
    (void)stream.shutdown(ec);
    if (ec == boost::asio::error::eof || ec == boost::asio::ssl::error::stream_truncated) {
      ec = {}; // LCOV_EXCL_LINE: platform TLS shutdown may report either benign condition.
    }

    if (out_status) *out_status = static_cast<int>(res.result_int());
    if (out_body) *out_body = res.body();
    return true;
  } catch (const std::exception& ex) {
    if (error) *error = ex.what();
    return false;
  }
}

GoogleTokenResponse parse_token_response(const std::string& body) {
  const auto json = nlohmann::json::parse(body);
  GoogleTokenResponse out;
  out.access_token = json.value("access_token", std::string());
  if (out.access_token.empty()) throw std::runtime_error("access token is missing or empty");
  out.refresh_token = json.value("refresh_token", std::string());
  out.expires_in = json.value("expires_in", static_cast<long long>(0));
  out.scope = json.value("scope", std::string());
  out.token_type = json.value("token_type", std::string());
  return out;
}

GoogleTokenResponse token_request(const std::vector<std::pair<std::string, std::string>>& fields) {
  int status = 0;
  std::string body;
  std::string error;
  if (!https_post_form(
          "oauth2.googleapis.com",
          "/token",
          form_encode(fields),
          &status,
          &body,
          &error
      )) {
    throw StorageError(
        StorageErrorCode::Unavailable,
        "Google token endpoint unreachable: " + error
    );
  }
  if (status == 400 || status == 401) {
    // Google returns 400 for both a malformed request and an invalid/expired/revoked
    // grant (e.g. a revoked refresh token) -- either way, re-authorizing is the fix, not
    // a retry, so both map to Authentication rather than a generic failure.
    throw StorageError(StorageErrorCode::Authentication, "Google token request rejected");
  }
  if (status != 200) {
    throw StorageError(
        StorageErrorCode::Transient,
        "Google token request failed: HTTP " + std::to_string(status)
    );
  }
  try {
    return parse_token_response(body);
  } catch (const std::exception&) {
    throw StorageError(StorageErrorCode::Unavailable, "Google token response is invalid");
  }
}

} // namespace

GoogleOAuthClient google_oauth_client_from_env() {
  const auto* client_id = std::getenv("HOLDER_GOOGLE_OAUTH_CLIENT_ID");
  const auto* client_secret = std::getenv("HOLDER_GOOGLE_OAUTH_CLIENT_SECRET");
  if (client_id == nullptr || client_secret == nullptr) {
    throw std::runtime_error(
        "Google Drive is not configured on this daemon (HOLDER_GOOGLE_OAUTH_CLIENT_ID/"
        "HOLDER_GOOGLE_OAUTH_CLIENT_SECRET are not set)"
    );
  }
  return {client_id, client_secret};
}

std::string build_authorization_url(
    const GoogleOAuthClient& client,
    const std::string& redirect_uri,
    const std::string& scope,
    const std::string& code_challenge,
    const std::string& state
) {
  return "https://accounts.google.com/o/oauth2/v2/auth?" +
         form_encode({
             {"client_id", client.client_id},
             {"redirect_uri", redirect_uri},
             {"response_type", "code"},
             {"scope", scope},
             {"code_challenge", code_challenge},
             {"code_challenge_method", "S256"},
             {"state", state},
             // Without access_type=offline Google never issues a refresh_token at all;
             // without prompt=consent it only issues one on a user's very first consent
             // for this client, which would make reconnecting after a revoke silently
             // stop working. Always forcing the consent screen keeps reconnecting
             // reliable at the cost of an extra click every time.
             {"access_type", "offline"},
             {"prompt", "consent"},
         });
}

GoogleTokenResponse exchange_authorization_code(
    const GoogleOAuthClient& client,
    const std::string& redirect_uri,
    const std::string& code,
    const std::string& code_verifier
) {
  return token_request({
      {"client_id", client.client_id},
      {"client_secret", client.client_secret},
      {"code", code},
      {"code_verifier", code_verifier},
      {"grant_type", "authorization_code"},
      {"redirect_uri", redirect_uri},
  });
}

GoogleTokenResponse refresh_access_token(
    const GoogleOAuthClient& client,
    const std::string& refresh_token
) {
  return token_request({
      {"client_id", client.client_id},
      {"client_secret", client.client_secret},
      {"refresh_token", refresh_token},
      {"grant_type", "refresh_token"},
  });
}

} // namespace holder::storage::google
