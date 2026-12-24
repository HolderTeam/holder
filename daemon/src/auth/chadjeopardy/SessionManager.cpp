#include "auth/chadjeopardy/SessionManager.h"

#include "api/support/Time.h"
#include "api/support/UrlQuery.h"
#include "identity/Uuid.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>

namespace holder::auth::chadjeopardy {
namespace {

using namespace std::chrono_literals;
constexpr auto kSignInLifetime = 5min;

auto find_account(SavedSessions& sessions, std::string_view client_id) {
  return std::ranges::find_if(sessions.accounts, [&](const SavedSession& account) {
    return account.registration.client_id == client_id;
  });
}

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

SignInProgress SessionManager::start(const std::optional<std::string>& client_id) {
  std::lock_guard worker_lock(worker_mutex_);
  {
    std::lock_guard lock(state_mutex_);
    if (progress_ && progress_->status == SignInStatus::Pending) return *progress_;
  }
  if (worker_.joinable()) worker_.join();

  std::lock_guard lock(state_mutex_);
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
  auto attempt = OAuthClient::begin(port, host_id, std::move(registration));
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
  try {
    auto result = client_.exchange(attempt, *callback);
    std::lock_guard lock(state_mutex_);
    if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) {
      return {400, "Sign-in was cancelled. Return to Holder.", true};
    }
    auto next = load_locked();
    const auto account = find_account(next, result.registration.client_id);
    if (account != next.accounts.end() &&
        account->registration.subject != result.registration.subject) {
      finish_locked(SignInStatus::Failed, "The provider returned a different account.");
      return {400, "Sign-in failed. Return to Holder for details.", true};
    }
    const auto expires_at = api::support::now_epoch_seconds() + result.tokens.expires_in;
    SavedSession session{
        std::move(result.registration),
        std::move(result.identity.email),
        std::move(result.tokens),
        expires_at
    };
    next.active_client_id = session.registration.client_id;
    if (account == next.accounts.end()) {
      next.accounts.push_back(std::move(session));
    } else {
      *account = std::move(session);
    }
    persist_locked(std::move(next));
    finish_locked(SignInStatus::Connected);
    return {200, "Sign-in completed. You can return to Holder.", true};
  } catch (const OAuthError& error) {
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
        account.tokens.allows_plan_use(),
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

bool SessionManager::disconnect(std::string_view client_id) {
  std::lock_guard worker_lock(worker_mutex_);
  std::lock_guard lock(state_mutex_);
  auto next = load_locked();
  const auto account = find_account(next, client_id);
  if (account == next.accounts.end()) return false;
  client_.revoke(account->registration.client_id, account->tokens.refresh_token);
  if (progress_ && progress_->status == SignInStatus::Pending) {
    finish_locked(SignInStatus::Cancelled, "Sign-in was cancelled when the account disconnected.");
    worker_.request_stop();
  }
  next.accounts.erase(account);
  if (next.active_client_id == client_id) next.active_client_id.clear();
  persist_locked(std::move(next), true);
  return true;
}

std::string SessionManager::access_token() {
  std::lock_guard lock(state_mutex_);
  auto& sessions = load_locked();
  const auto account = find_account(sessions, sessions.active_client_id);
  if (account == sessions.accounts.end())
    throw std::runtime_error("Sign in to use the provider plan");
  if (account->expires_at <= api::support::now_epoch_seconds() + 60) {
    auto next = sessions;
    auto refreshed = find_account(next, sessions.active_client_id);
    refreshed->tokens = client_.refresh(refreshed->registration.client_id, refreshed->tokens);
    refreshed->expires_at = api::support::now_epoch_seconds() + refreshed->tokens.expires_in;
    persist_locked(std::move(next), true);
  }
  const auto& tokens = find_account(*saved_, saved_->active_client_id)->tokens;
  if (!tokens.allows_plan_use()) {
    throw OAuthError(
        OAuthErrorCode::PlanPermissionMissing,
        "Permission to use the plan was not granted"
    );
  }
  return tokens.access_token;
}

} // namespace holder::auth::chadjeopardy
