#pragma once

#include "auth/chadjeopardy/IdToken.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::auth::chadjeopardy {

inline constexpr std::string_view kCallbackPath = "/auth/callback";

struct Registration {
  std::string client_id;
  std::string subject;
};

struct SignInAttempt {
  std::string authorization_url;
  std::string redirect_uri;
  std::string state;
  std::string nonce;
  std::string code_verifier;
  std::string client_id;
  std::string expected_subject;

  bool accepts_state(std::string_view received) const;
  bool is_registration() const;
};

struct AuthorizationCallback {
  std::string state;
  std::string code;
  std::string client_id;
  std::string error;
};

struct Tokens {
  std::string access_token;
  std::string refresh_token;
  std::string id_token;
  std::string scope;
  int expires_in = 0;

  bool allows_plan_use() const;
};

struct SignInResult {
  Registration registration;
  AccountIdentity identity;
  Tokens tokens;
};

enum class OAuthErrorCode {
  InvalidCallback,
  Cancelled,
  GrantRejected,
  SignInRequired,
  PlanPermissionMissing,
  Unavailable,
  InvalidResponse
};

class OAuthError : public std::runtime_error {
 public:
  OAuthError(OAuthErrorCode code, const char* message)
      : std::runtime_error(message),
        code_(code) {}
  OAuthErrorCode code() const noexcept { return code_; }

 private:
  OAuthErrorCode code_;
};

struct OAuthHttpResponse {
  long status;
  std::string body;
};

class OAuthClient {
 public:
  // A body denotes POST. A request without a body is GET.
  using Transport = std::function<
      OAuthHttpResponse(const std::string& url, const std::optional<std::string>& body)>;
  using GrantIssued =
      std::function<void(const std::string& client_id, const std::string& refresh_token)>;

  explicit OAuthClient(Transport transport = {});

  // Start the loopback listener first and pass its bound port. The caller owns attempt
  // expiry and must consume the attempt once, regardless of the callback outcome.
  static SignInAttempt begin(
      std::uint16_t loopback_port,
      const std::string& host_id,
      std::optional<Registration> registration = std::nullopt,
      bool request_plan_consent = false
  );
  // After an initial exchange returns invalid_grant, start a fresh authorization
  // with the callback's issued ID. The account is still unverified.
  static SignInAttempt retry_registration(
      std::uint16_t loopback_port,
      const std::string& host_id,
      const std::string& issued_client_id
  );
  // Report a newly issued refresh token before validation so its owner can discard a failed grant.
  SignInResult exchange(
      const SignInAttempt& attempt,
      const AuthorizationCallback& callback,
      const GrantIssued& grant_issued = {}
  ) const;
  // The session owner serializes refreshes and saves the full result atomically.
  Tokens refresh(const std::string& issued_client_id, const Tokens& current) const;
  void revoke(const std::string& issued_client_id, const std::string& refresh_token) const;

 private:
  Transport request_;
};

} // namespace holder::auth::chadjeopardy
