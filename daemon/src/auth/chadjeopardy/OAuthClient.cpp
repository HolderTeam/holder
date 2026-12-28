#include "auth/chadjeopardy/OAuthClient.h"

#include "auth/OAuthRequest.h"
#include "platform/CurlCertificates.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <openssl/crypto.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <sstream>
#include <string_view>

namespace holder::auth::chadjeopardy {
namespace {

using holder::auth::oauth::form_encode;

constexpr char kAuthorizeUrl[] = "https://auth.openai.com/api/accounts/authorize";
constexpr char kTokenUrl[] = "https://auth.openai.com/api/accounts/oauth/token";
constexpr char kRevocationUrl[] = "https://auth.openai.com/api/accounts/oauth/revoke";
constexpr char kJwksUrl[] = "https://auth.openai.com/.well-known/jwks.json";
constexpr char kResource[] = "https://api.openai.com/v1";
constexpr char kDynamicClient[] = "dynamic_agent_client";
constexpr char kPlanScope[] = "chatgpt.tokens.use.direct";
constexpr std::size_t kMaxResponseBytes = 256 * 1024;

std::size_t collect_body(char* bytes, std::size_t size, std::size_t count, void* opaque) noexcept {
  if (size != 0 && count > kMaxResponseBytes / size) return 0;
  auto& body = *static_cast<std::string*>(opaque);
  const auto length = size * count;
  if (length > kMaxResponseBytes - body.size()) return 0;
  try {
    body.append(bytes, length);
    return length;
  } catch (...) {
    return 0;
  }
}

OAuthHttpResponse https_request(const std::string& url, const std::optional<std::string>& form) {
  static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(
      initialized == CURLE_OK ? curl_easy_init() : nullptr,
      curl_easy_cleanup
  );
  if (!handle) throw OAuthError(OAuthErrorCode::Unavailable, "Could not start the sign-in request");

  OAuthHttpResponse response{};
  curl_easy_setopt(handle.get(), CURLOPT_URL, url.c_str());
  curl_easy_setopt(handle.get(), CURLOPT_PROTOCOLS_STR, "https");
  holder::platform::use_certificate_file(handle.get());
  curl_easy_setopt(handle.get(), CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(handle.get(), CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(handle.get(), CURLOPT_SSL_VERIFYHOST, 2L);
  curl_easy_setopt(handle.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle.get(), CURLOPT_CONNECTTIMEOUT, 5L);
  curl_easy_setopt(handle.get(), CURLOPT_TIMEOUT, 15L);
  curl_easy_setopt(handle.get(), CURLOPT_WRITEFUNCTION, collect_body);
  curl_easy_setopt(handle.get(), CURLOPT_WRITEDATA, &response.body);
  if (form) {
    // libcurl uses application/x-www-form-urlencoded for CURLOPT_POSTFIELDS.
    curl_easy_setopt(
        handle.get(),
        CURLOPT_POSTFIELDSIZE_LARGE,
        static_cast<curl_off_t>(form->size())
    );
    curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, form->c_str());
  }
  if (curl_easy_perform(handle.get()) != CURLE_OK ||
      curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &response.status) != CURLE_OK) {
    throw OAuthError(OAuthErrorCode::Unavailable, "Could not reach the sign-in service");
  }
  return response;
}

void require_success(const OAuthHttpResponse& response) {
  if (response.status == 200) return;
  if (response.status == 400 || response.status == 401) {
    const auto body = nlohmann::json::parse(response.body, nullptr, false);
    if (body.is_object() && body.contains("error")) {
      const auto& code = body.at("error");
      if (code == "invalid_grant" || code == "invalid_refresh_token" || code == "token_expired" ||
          code == "refresh_token_expired" || code == "refresh_token_invalidated" ||
          code == "refresh_token_reused") {
        throw OAuthError(OAuthErrorCode::GrantRejected, "The provider rejected the sign-in grant");
      }
    }
  }
  throw OAuthError(OAuthErrorCode::Unavailable, "The sign-in service returned an error");
}

bool valid_credential(std::string_view value) {
  return !value.empty() && std::ranges::all_of(value, [](unsigned char ch) {
    return ch >= 0x21 && ch <= 0x7e;
  });
}

bool issued_client(std::string_view value) {
  return valid_credential(value) && value != kDynamicClient;
}

Tokens parse_tokens(
    const std::string& response,
    const Tokens* current = nullptr,
    const std::function<void(const std::string&)>& refresh_token_issued = {}
) {
  try {
    const auto document = nlohmann::json::parse(response);
    auto refresh_token =
        document.value("refresh_token", current ? current->refresh_token : std::string{});
    if (refresh_token_issued && valid_credential(refresh_token))
      refresh_token_issued(refresh_token);
    const auto lifetime = document.value("expires_in", nlohmann::json(0));
    if (!lifetime.is_number_integer()) throw std::runtime_error("Invalid token lifetime");
    const auto expires = lifetime.get<long long>();
    auto type = document.value("token_type", std::string{});
    std::ranges::transform(type, type.begin(), [](unsigned char ch) {
      return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : static_cast<char>(ch);
    });
    Tokens tokens{
        document.value("access_token", std::string{}),
        std::move(refresh_token),
        current ? current->id_token : document.at("id_token").get<std::string>(),
        document.value("scope", current ? current->scope : std::string{}),
        0
    };
    const bool renewable = current || tokens.allows_plan_use();
    if (!valid_credential(tokens.id_token) ||
        ((renewable || !tokens.access_token.empty()) &&
         (!valid_credential(tokens.access_token) || type != "bearer" || expires <= 0 ||
          expires > std::numeric_limits<int>::max())) ||
        ((renewable || !tokens.refresh_token.empty()) && !valid_credential(tokens.refresh_token))) {
      throw std::runtime_error("Invalid token credentials");
    }
    if (!tokens.access_token.empty()) tokens.expires_in = static_cast<int>(expires);
    return tokens;
  } catch (const std::exception&) {
    throw OAuthError(
        OAuthErrorCode::InvalidResponse,
        "The provider returned invalid sign-in credentials"
    );
  }
}

SignInAttempt make_attempt(
    std::uint16_t loopback_port,
    const std::string& host_id,
    Registration registration,
    bool request_plan_consent = false
) {
  if (loopback_port == 0 || host_id.empty()) {
    throw std::invalid_argument("Missing sign-in context");
  }
  auto pkce = oauth::generate_pkce_challenge();
  SignInAttempt attempt{
      .authorization_url = {},
      .redirect_uri = "http://127.0.0.1:" + std::to_string(loopback_port) +
                      std::string(kCallbackPath),
      .state = oauth::generate_state(),
      .nonce = oauth::generate_state(),
      .code_verifier = std::move(pkce.code_verifier),
      .client_id = std::move(registration.client_id),
      .expected_subject = std::move(registration.subject),
  };
  std::vector<std::pair<std::string, std::string>> form{
      {"client_id", attempt.client_id},
      {"ext_agent_host_id", host_id},
      {"scope", "openid profile email offline_access resource.invoke chatgpt.tokens.use.direct"},
      {"response_type", "code"},
      {"resource", kResource},
      {"redirect_uri", attempt.redirect_uri},
      {"state", attempt.state},
      {"nonce", attempt.nonce},
      {"code_challenge", pkce.code_challenge},
      {"code_challenge_method", "S256"},
  };
  if (attempt.client_id == kDynamicClient) form.emplace_back("agent_name_hint", "Holder");
  if (request_plan_consent) form.emplace_back("prompt", "consent");
  attempt.authorization_url = kAuthorizeUrl + std::string("?") + form_encode(form);
  return attempt;
}

} // namespace

bool Tokens::allows_plan_use() const {
  std::istringstream scopes(scope);
  for (std::string item; scopes >> item;) {
    if (item == kPlanScope) return true;
  }
  return false;
}

OAuthClient::OAuthClient(Transport transport)
    : request_(transport ? std::move(transport) : https_request) {}

bool SignInAttempt::accepts_state(std::string_view received) const {
  return !state.empty() && state.size() == received.size() &&
         CRYPTO_memcmp(state.data(), received.data(), state.size()) == 0;
}

bool SignInAttempt::is_registration() const { return client_id == kDynamicClient; }

SignInAttempt OAuthClient::begin(
    std::uint16_t loopback_port,
    const std::string& host_id,
    std::optional<Registration> registration,
    bool request_plan_consent
) {
  if (!registration) return make_attempt(loopback_port, host_id, {kDynamicClient, {}});
  if (!issued_client(registration->client_id) || registration->subject.empty()) {
    throw std::invalid_argument("Missing registration context");
  }
  return make_attempt(loopback_port, host_id, std::move(*registration), request_plan_consent);
}

SignInAttempt OAuthClient::retry_registration(
    std::uint16_t loopback_port,
    const std::string& host_id,
    const std::string& issued_client_id
) {
  if (!issued_client(issued_client_id)) {
    throw std::invalid_argument("Missing issued client ID");
  }
  return make_attempt(loopback_port, host_id, {issued_client_id, {}});
}

SignInResult OAuthClient::exchange(
    const SignInAttempt& attempt,
    const AuthorizationCallback& callback,
    const GrantIssued& grant_issued
) const {
  if (!attempt.accepts_state(callback.state)) {
    throw OAuthError(OAuthErrorCode::InvalidCallback, "Could not verify the sign-in callback");
  }
  if (callback.error == "access_denied") {
    throw OAuthError(OAuthErrorCode::Cancelled, "Sign-in was cancelled");
  }
  if (!callback.error.empty() || callback.code.empty()) {
    throw OAuthError(OAuthErrorCode::InvalidCallback, "Sign-in did not return a usable code");
  }
  const auto& client_id = attempt.is_registration() ? callback.client_id : attempt.client_id;
  if (!issued_client(client_id) ||
      (!callback.client_id.empty() && callback.client_id != client_id)) {
    throw OAuthError(OAuthErrorCode::InvalidCallback, "Sign-in returned an unexpected client");
  }

  const auto response = request_(
      kTokenUrl,
      form_encode({
          {"grant_type", "authorization_code"},
          {"client_id", client_id},
          {"code", callback.code},
          {"code_verifier", attempt.code_verifier},
          {"redirect_uri", attempt.redirect_uri},
          {"resource", kResource},
      })
  );
  require_success(response);
  auto tokens = parse_tokens(response.body, nullptr, [&](const auto& token) {
    if (grant_issued) grant_issued(client_id, token);
  });
  const auto jwks = request_(kJwksUrl, std::nullopt);
  require_success(jwks);
  AccountIdentity identity;
  try {
    identity = verify_id_token(tokens.id_token, jwks.body, client_id, attempt.nonce);
  } catch (const std::runtime_error&) {
    throw OAuthError(OAuthErrorCode::InvalidResponse, "The provider returned an invalid ID token");
  }
  if (!attempt.expected_subject.empty() && attempt.expected_subject != identity.subject) {
    throw OAuthError(OAuthErrorCode::InvalidResponse, "The provider returned a different account");
  }
  return {{client_id, identity.subject}, std::move(identity), std::move(tokens)};
}

Tokens OAuthClient::refresh(const std::string& issued_client_id, const Tokens& current) const {
  if (!issued_client(issued_client_id) || !valid_credential(current.refresh_token)) {
    throw std::invalid_argument("Missing refresh credentials");
  }
  const auto response = request_(
      kTokenUrl,
      form_encode({
          {"grant_type", "refresh_token"},
          {"client_id", issued_client_id},
          {"refresh_token", current.refresh_token},
          {"resource", kResource},
      })
  );
  require_success(response);
  // Keep the original verified ID token for future sign-in hints.
  return parse_tokens(response.body, &current);
}

void OAuthClient::revoke(const std::string& issued_client_id, const std::string& refresh_token)
    const {
  if (!issued_client(issued_client_id) || !valid_credential(refresh_token)) {
    throw std::invalid_argument("Missing revocation credentials");
  }
  const auto response = request_(
      kRevocationUrl,
      form_encode({
          {"token", refresh_token},
          {"token_type_hint", "refresh_token"},
          {"client_id", issued_client_id},
      })
  );
  require_success(response);
}

} // namespace holder::auth::chadjeopardy
