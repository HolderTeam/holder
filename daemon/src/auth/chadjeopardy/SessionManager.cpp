#include "auth/chadjeopardy/SessionManager.h"

#include "api/support/Time.h"
#include "api/support/UrlQuery.h"
#include "identity/Uuid.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>

namespace holder::auth::chadjeopardy {

const char* plan_authorization_error_code(OAuthErrorCode code) {
  switch (code) {
  case OAuthErrorCode::SignInRequired:
  case OAuthErrorCode::GrantRejected:
    return "provider_sign_in_required";
  case OAuthErrorCode::PlanPermissionMissing:
    return "provider_plan_permission_required";
  default:
    return "provider_unavailable";
  }
}

namespace {

using namespace std::chrono_literals;
constexpr auto kSignInLifetime = 5min;

auto find_account(SavedSessions& sessions, std::string_view client_id) {
  return std::ranges::find_if(sessions.accounts, [&](const SavedSession& account) {
    return account.registration.client_id == client_id;
  });
}

// Nothing the provider sends names the workspace a registration is for, so two of one person's may
// be the same one or two different ones. Both are kept, and the person is told.
constexpr char kAnotherConnection[] =
    "You already had a connection here. If both are for the same ChatGPT workspace, disconnect the "
    "older one.";

std::optional<AuthorizationCallback> parse_callback(std::string_view target) {
  const auto separator = target.find('?');
  if (separator == target.npos || target.substr(0, separator) != kCallbackPath) return std::nullopt;
  try {
    auto values = api::support::decode_query(target.substr(separator + 1));
    return AuthorizationCallback{
        std::move(values["state"]),
        std::move(values["code"]),
        std::move(values["client_id"]),
        std::move(values["error"])
    };
  } catch (const std::invalid_argument&) {
    return std::nullopt;
  }
}

} // namespace

SessionManager::SessionManager(SessionStore store, OAuthClient client, PlanClient plan)
    : store_(std::move(store)),
      client_(std::move(client)),
      plan_(std::move(plan)) {}

SavedSessions& SessionManager::load_locked() {
  if (!saved_) {
    saved_ = store_.load();
    if (!saved_) saved_ = SavedSessions{"urn:uuid:" + identity::uuid_v4(), {}, {}};
  }
  if (unsaved_) {
    store_.save(*saved_);
    unsaved_ = false;
  }
  return *saved_;
}

void SessionManager::persist_locked(SavedSessions sessions, bool keep_on_failure) {
  try {
    store_.save(sessions);
  } catch (...) {
    if (keep_on_failure) {
      saved_ = std::move(sessions);
      unsaved_ = true;
    }
    throw;
  }
  saved_ = std::move(sessions);
  unsaved_ = false;
}

SignInProgress SessionManager::start(
    const std::optional<std::string>& client_id,
    bool request_plan_consent,
    bool recover
) {
  if ((request_plan_consent && !client_id) || (recover && client_id)) {
    throw std::invalid_argument("Invalid provider sign-in options");
  }
  std::lock_guard worker_lock(worker_mutex_);
  {
    std::lock_guard lock(state_mutex_);
    if (progress_ && progress_->status == SignInStatus::Pending) {
      if (!recover && pending_client_ == client_id && pending_consent_ == request_plan_consent)
        return *progress_;
      throw SignInAlreadyPending(progress_->id);
    }
  }
  if (worker_.joinable()) worker_.join();

  std::lock_guard lock(state_mutex_);
  if (recover) {
    // Check the file even if its accounts are in memory: its key may have gone since they were
    // read. Accounts in memory are then saved again under a new key.
    try {
      (void)store_.load();
    } catch (const UnreadableSessionStore&) {
      store_.quarantine();
    }
  }
  auto& persisted = load_locked();
  const auto host_id = persisted.host_id;
  std::optional<Registration> registration;
  if (client_id) {
    const auto account = find_account(persisted, *client_id);
    if (account == persisted.accounts.end())
      throw std::invalid_argument("Unknown provider account");
    registration = account->registration;
  }
  // Persist the host identifier before starting authorization.
  store_.save(persisted);
  auto listener = std::make_unique<oauth::LoopbackListener>();
  const auto port = listener->port();
  auto attempt = OAuthClient::begin(port, host_id, std::move(registration), request_plan_consent);
  auto result =
      SignInProgress{identity::uuid_v4(), SignInStatus::Pending, attempt.authorization_url, {}};
  worker_ = std::jthread([this,
                          listener = std::move(listener),
                          attempt = std::move(attempt),
                          id = result.id,
                          port,
                          host_id](std::stop_token stop) mutable {
    try {
      listener->run(stop, kSignInLifetime, [&](std::string_view target) {
        return receive(id, attempt, target, port, host_id);
      });
      std::lock_guard lock(state_mutex_);
      if (progress_ && progress_->id == id && progress_->status == SignInStatus::Pending) {
        finish_locked(SignInStatus::Expired, "The sign-in attempt expired.");
      }
    } catch (const std::exception&) {
      std::lock_guard lock(state_mutex_);
      if (progress_ && progress_->id == id && progress_->status == SignInStatus::Pending) {
        finish_locked(SignInStatus::Failed, "The sign-in listener stopped unexpectedly.");
      }
    }
  });
  progress_ = result;
  pending_client_ = client_id;
  pending_consent_ = request_plan_consent;
  return result;
}

std::optional<SignInProgress> SessionManager::progress(std::string_view id) const {
  std::lock_guard lock(state_mutex_);
  if (!progress_ || progress_->id != id) return std::nullopt;
  return progress_;
}

bool SessionManager::cancel(std::string_view id) {
  std::lock_guard worker_lock(worker_mutex_);
  std::lock_guard lock(state_mutex_);
  if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) return false;
  finish_locked(SignInStatus::Cancelled, "Sign-in was cancelled.");
  worker_.request_stop();
  return true;
}

void SessionManager::finish_locked(SignInStatus status, std::string message) {
  progress_->status = status;
  progress_->authorization_url.clear();
  progress_->message = std::move(message);
}

void SessionManager::discard_grant(
    const std::string& client_id,
    const std::string& refresh_token
) noexcept {
  if (refresh_token.empty()) return;
  try {
    {
      std::lock_guard lock(state_mutex_);
      if (saved_) {
        const auto account = find_account(*saved_, client_id);
        if (account != saved_->accounts.end() && account->tokens.refresh_token == refresh_token)
          return;
      }
    }
    client_.revoke(client_id, refresh_token);
  } catch (...) {
    // The uncommitted grant cannot be used locally. Revocation is best effort.
  }
}

oauth::CallbackReply SessionManager::receive(
    std::string_view id,
    SignInAttempt& attempt,
    std::string_view target,
    std::uint16_t port,
    const std::string& host_id
) {
  const auto callback = parse_callback(target);
  if (!callback || !attempt.accepts_state(callback->state)) {
    return {400, "Could not verify the sign-in callback.", false};
  }
  {
    std::lock_guard lock(state_mutex_);
    if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) {
      return {400, "Sign-in was cancelled. Return to Holder.", true};
    }
  }
  std::optional<std::pair<std::string, std::string>> uncommitted_grant;
  const auto discard_uncommitted_grant = [&] {
    if (uncommitted_grant) discard_grant(uncommitted_grant->first, uncommitted_grant->second);
  };
  try {
    auto result = client_.exchange(attempt, *callback, [&](const auto& client, const auto& token) {
      uncommitted_grant.emplace(client, token);
    });
    std::unique_lock lock(state_mutex_);
    if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) {
      lock.unlock();
      discard_uncommitted_grant();
      return {400, "Sign-in was cancelled. Return to Holder.", true};
    }
    auto next = load_locked();
    const auto account = find_account(next, result.registration.client_id);
    if (account != next.accounts.end() &&
        account->registration.subject != result.registration.subject) {
      finish_locked(SignInStatus::Failed, "The provider returned a different account.");
      lock.unlock();
      discard_uncommitted_grant();
      return {400, "Sign-in failed. Return to Holder for details.", true};
    }
    const auto expires_at = api::support::now_epoch_seconds() + result.tokens.expires_in;
    const bool allows_plan_use = result.tokens.allows_plan_use();
    SavedSession session{
        std::move(result.registration),
        std::move(result.identity.email),
        std::move(result.tokens),
        expires_at
    };
    if (!allows_plan_use && account != next.accounts.end() && !account->needs_sign_in &&
        account->tokens.allows_plan_use()) {
      // Keep the sign-in that works. Revoking the new grant could end the account's earlier one
      // too.
      uncommitted_grant.reset();
      finish_locked(
          SignInStatus::Connected,
          "Permission to use the plan was not granted, so your earlier sign-in is still in use."
      );
      return {200, "Nothing changed. You can return to Holder.", true};
    }
    const auto active = find_account(next, next.active_client_id);
    if (allows_plan_use || active == next.accounts.end() || active->needs_sign_in ||
        !active->tokens.allows_plan_use()) {
      next.active_client_id = session.registration.client_id;
    }
    const bool has_another = account == next.accounts.end() &&
                             std::ranges::any_of(next.accounts, [&](const SavedSession& other) {
                               return other.registration.subject == session.registration.subject;
                             });
    if (account == next.accounts.end()) {
      next.accounts.push_back(std::move(session));
    } else {
      *account = std::move(session);
    }
    persist_locked(std::move(next));
    uncommitted_grant.reset();
    std::string message = allows_plan_use
                              ? ""
                              : "Signed in. Permission to use the plan was not granted.";
    if (has_another) message += (message.empty() ? "" : " ") + std::string(kAnotherConnection);
    finish_locked(SignInStatus::Connected, std::move(message));
    return {200, "Sign-in completed. You can return to Holder.", true};
  } catch (const OAuthError& error) {
    discard_uncommitted_grant();
    std::lock_guard lock(state_mutex_);
    if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) {
      return {400, "Sign-in was cancelled. Return to Holder.", true};
    }
    if (error.code() == OAuthErrorCode::GrantRejected && attempt.is_registration()) {
      attempt = OAuthClient::retry_registration(port, host_id, callback->client_id);
      progress_->authorization_url = attempt.authorization_url;
      return {400, "Return to Holder to continue signing in.", false};
    }
    if (error.code() == OAuthErrorCode::Cancelled) {
      finish_locked(SignInStatus::Cancelled, error.what());
      return {200, "Sign-in was cancelled. Return to Holder.", true};
    }
    finish_locked(SignInStatus::Failed, error.what());
  } catch (const std::exception&) {
    discard_uncommitted_grant();
    std::lock_guard lock(state_mutex_);
    if (progress_ && progress_->id == id && progress_->status == SignInStatus::Pending) {
      finish_locked(SignInStatus::Failed, "Could not save the provider sign-in.");
    }
  }
  return {400, "Sign-in failed. Return to Holder for details.", true};
}

std::vector<ConnectedAccount> SessionManager::accounts() {
  std::lock_guard lock(state_mutex_);
  const auto& sessions = load_locked();
  std::vector<ConnectedAccount> accounts;
  for (const auto& account : sessions.accounts) {
    accounts.push_back({
        account.registration.client_id,
        account.email,
        account.registration.client_id == sessions.active_client_id,
        !account.needs_sign_in && account.tokens.allows_plan_use(),
        account.needs_sign_in,
    });
  }
  return accounts;
}

bool SessionManager::select(std::string_view client_id) {
  std::lock_guard lock(state_mutex_);
  auto next = load_locked();
  if (find_account(next, client_id) == next.accounts.end()) return false;
  next.active_client_id = client_id;
  persist_locked(std::move(next));
  return true;
}

DisconnectResult SessionManager::disconnect(std::string_view client_id) {
  std::lock_guard renewal_lock(refresh_mutex_);
  std::string refresh_token;
  {
    std::lock_guard worker_lock(worker_mutex_);
    std::lock_guard lock(state_mutex_);
    auto next = load_locked();
    const auto account = find_account(next, client_id);
    if (account == next.accounts.end()) return DisconnectResult::Missing;
    refresh_token = account->tokens.refresh_token;
    if (progress_ && progress_->status == SignInStatus::Pending &&
        (!pending_client_ || pending_client_ == client_id)) {
      finish_locked(
          SignInStatus::Cancelled,
          "Sign-in was cancelled when the account disconnected."
      );
      worker_.request_stop();
    }
    next.accounts.erase(account);
    if (next.active_client_id == client_id) next.active_client_id.clear();
    persist_locked(std::move(next));
  }
  if (!refresh_token.empty()) {
    try {
      client_.revoke(std::string(client_id), refresh_token);
    } catch (const OAuthError& error) {
      if (error.code() != OAuthErrorCode::GrantRejected)
        return DisconnectResult::RevocationUnconfirmed;
    } catch (const std::exception&) {
      return DisconnectResult::RevocationUnconfirmed;
    }
  }
  return DisconnectResult::Revoked;
}

std::string SessionManager::access_token() { return authorization().access_token; }

SessionAuthorization SessionManager::authorization(const SessionAuthorization* rejected) {
  std::lock_guard renewal_lock(refresh_mutex_);
  if (stopping_.load()) {
    throw PlanError("provider_request_cancelled", "The daemon is shutting down.");
  }
  std::unique_lock lock(state_mutex_);
  auto& sessions = load_locked();
  const auto account = find_account(sessions, sessions.active_client_id);
  if (account == sessions.accounts.end() || account->needs_sign_in) {
    throw OAuthError(OAuthErrorCode::SignInRequired, "Sign in to use the provider plan");
  }
  if (!account->tokens.allows_plan_use()) {
    throw OAuthError(
        OAuthErrorCode::PlanPermissionMissing,
        "Permission to use the plan was not granted"
    );
  }
  const auto client_id = account->registration.client_id;
  if (rejected && rejected->client_id != client_id) {
    throw OAuthError(OAuthErrorCode::SignInRequired, "The active provider account changed");
  }
  if (account->expires_at > api::support::now_epoch_seconds() + 60 &&
      (!rejected || rejected->access_token != account->tokens.access_token)) {
    return {client_id, account->tokens.access_token};
  }
  const auto previous = account->tokens;
  lock.unlock();
  std::optional<Tokens> replacement;
  try {
    replacement = client_.refresh(client_id, previous);
  } catch (const OAuthError& error) {
    if (error.code() != OAuthErrorCode::GrantRejected) throw;
  }
  lock.lock();
  auto next = load_locked();
  const auto refreshed = find_account(next, client_id);
  if (refreshed == next.accounts.end() ||
      refreshed->tokens.refresh_token != previous.refresh_token) {
    throw OAuthError(OAuthErrorCode::SignInRequired, "The provider account changed during refresh");
  }
  if (!replacement) {
    refreshed->needs_sign_in = true;
    refreshed->tokens.access_token.clear();
    refreshed->tokens.refresh_token.clear();
    refreshed->expires_at = 0;
    persist_locked(std::move(next), true);
    throw OAuthError(OAuthErrorCode::SignInRequired, "Sign in again to use the provider plan");
  }
  const bool still_active = next.active_client_id == client_id;
  const bool allows_plan_use = replacement->allows_plan_use();
  const auto access = replacement->access_token;
  refreshed->expires_at = api::support::now_epoch_seconds() + replacement->expires_in;
  refreshed->tokens = std::move(*replacement);
  persist_locked(std::move(next), true);
  if (!still_active) {
    throw OAuthError(OAuthErrorCode::SignInRequired, "The active provider account changed");
  }
  if (!allows_plan_use) {
    throw OAuthError(
        OAuthErrorCode::PlanPermissionMissing,
        "Permission to use the plan was removed"
    );
  }
  return {client_id, access};
}

std::vector<PlanModel> SessionManager::plan_models(SessionAuthorization& session) {
  try {
    return plan_.models(session.access_token, &stopping_);
  } catch (const PlanError& error) {
    if (error.code != "provider_authentication_failed") throw;
  }
  session = authorization(&session);
  return plan_.models(session.access_token, &stopping_);
}

std::string SessionManager::run_plan(
    const std::string& access_token,
    const std::string& model,
    const std::string& prompt,
    const PlanClient::TextDelta& on_delta,
    const holder::ai::AssistantTools* tools
) {
  return plan_.run(access_token, model, prompt, on_delta, &stopping_, tools);
}

} // namespace holder::auth::chadjeopardy
