#pragma once

#include "auth/LoopbackListener.h"
#include "auth/chadjeopardy/PlanClient.h"
#include "auth/chadjeopardy/SessionStore.h"

#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

namespace holder::auth::chadjeopardy {

// The plan's own on/off setting. The "chadjeopardy" setting is for its API key: the two are paid
// for separately, so turning one on must not turn on the other.
inline constexpr char kPlanSetting[] = "chadjeopardy-plan";

enum class SignInStatus { Pending, Connected, Cancelled, Expired, Failed };
enum class DisconnectResult { Missing, Revoked, RevocationUnconfirmed };

class SignInAlreadyPending : public std::runtime_error {
 public:
  explicit SignInAlreadyPending(const std::string& id)
      : std::runtime_error("Another sign-in is pending. Cancel attempt " + id + " first.") {}
};

struct SignInProgress {
  std::string id;
  SignInStatus status;
  std::string authorization_url;
  std::string message;
};

struct ConnectedAccount {
  std::string client_id;
  std::string email;
  bool active;
  bool allows_plan_use;
  bool needs_sign_in;
};

struct SessionAuthorization {
  std::string client_id;
  std::string access_token;
};

const char* plan_authorization_error_code(OAuthErrorCode code);

class SessionManager {
 public:
  explicit SessionManager(
      SessionStore store,
      OAuthClient client = OAuthClient{},
      PlanClient plan = PlanClient{}
  );

  SignInProgress start(
      const std::optional<std::string>& client_id = std::nullopt,
      bool request_plan_consent = false,
      bool recover = false
  );
  std::optional<SignInProgress> progress(std::string_view id) const;
  bool cancel(std::string_view id);
  std::vector<ConnectedAccount> accounts();
  bool select(std::string_view client_id);
  DisconnectResult disconnect(std::string_view client_id);
  std::string access_token();
  SessionAuthorization authorization(const SessionAuthorization* rejected = nullptr);
  std::vector<PlanModel> plan_models(SessionAuthorization& session);
  std::string run_plan(
      const std::string& access_token,
      const std::string& model,
      const std::string& prompt,
      const PlanClient::TextDelta& on_delta,
      const holder::ai::AssistantTools* tools = nullptr
  );
  void stop_plan_requests() { stopping_.store(true); }

 private:
  SavedSessions& load_locked();
  void persist_locked(SavedSessions sessions, bool keep_on_failure = false);
  oauth::CallbackReply receive(
      std::string_view id,
      SignInAttempt& attempt,
      std::string_view target,
      std::uint16_t port,
      const std::string& host_id
  );
  void finish_locked(SignInStatus status, std::string message = {});
  void discard_grant(const std::string& client_id, const std::string& refresh_token) noexcept;

  // Only start/cancel operate on the thread itself, and neither joins it with
  // state_mutex_ held. The worker is destroyed before the state it uses.
  std::mutex worker_mutex_;
  std::mutex refresh_mutex_;
  mutable std::mutex state_mutex_;
  SessionStore store_;
  OAuthClient client_;
  PlanClient plan_;
  std::atomic<bool> stopping_{false};
  std::optional<SavedSessions> saved_;
  std::optional<SignInProgress> progress_;
  std::optional<std::string> pending_client_;
  bool pending_consent_ = false;
  bool unsaved_ = false;
  std::jthread worker_;
};

} // namespace holder::auth::chadjeopardy
