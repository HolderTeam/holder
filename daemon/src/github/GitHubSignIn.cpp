#include "github/GitHubSignIn.h"

#include "api/support/Time.h"
#include "identity/Uuid.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <utility>

namespace holder::github {
namespace {

using nlohmann::json;
using std::chrono::seconds;

// The Holder Project Setup App, the one Android uses. A client ID is public.
constexpr const char* kClientId = "Iv23linTTVwa07QTSWAB";
constexpr const char* kDevelopmentClientId = "Iv23liFvueeHnGLLdbRz";
constexpr const char* kService = "holder.github";
constexpr const char* kStoredAccount = "sign-in";
constexpr const char* kCodePath = "/login/device/code";
constexpr const char* kTokenPath = "/login/oauth/access_token";
// Refresh a little early, so a token doesn't run out on its way to GitHub.
constexpr long long kRefreshEarlySeconds = 60;
constexpr seconds kSlowDown{5};
// How long to keep asking whose sign-in it is, once the person has approved it.
constexpr long long kAccountLookupSeconds = 600;

void wait_until_stopped(const std::stop_token& stop, seconds time) {
  std::mutex mutex;
  std::condition_variable_any changed;
  std::unique_lock lock(mutex);
  changed.wait_for(lock, stop, time, [] {
    return false;
  });
}

GitHubError sign_in_needed() { return {ErrorKind::Unauthorized, "Sign in to GitHub to continue."}; }

GitHubError unreadable() {
  return {ErrorKind::Unexpected, "GitHub's sign-in answer couldn't be read."};
}

GitHubError rate_limited(const HttpResponse& response) {
  GitHubError error(ErrorKind::RateLimited, "GitHub is limiting sign-ins. Try again later.");
  error.status = response.status;
  error.retry_after_seconds = response.retry_after_seconds;
  return error;
}

// What [use] does with the secret store, whose failures callers get as a GitHubError.
template <class Use> auto with_secrets(Use use) {
  try {
    return use();
  } catch (const std::exception& error) {
    throw GitHubError(
        ErrorKind::KeyringUnavailable,
        std::string("Couldn't use this device's saved GitHub sign-in: ") + error.what()
    );
  }
}

// GitHub's own name for a problem, or empty for none it named.
std::string error_in(const json& answer) {
  return answer.is_object() ? answer.value("error", std::string()) : std::string();
}

json parsed(const HttpResponse& response) {
  auto answer = json::parse(response.body, nullptr, false);
  return answer.is_object() ? answer : json::object();
}

} // namespace

std::string github_client_id() {
  const auto* id = std::getenv("HOLDER_GITHUB_CLIENT_ID");
  return id && *id ? id : kClientId;
}

std::string github_app_url() {
  return std::string("https://github.com/apps/holder-project-setup") +
         (github_client_id() == kDevelopmentClientId ? "-development" : "") + "/installations/new";
}

GitHubSignIn::GitHubSignIn(privacy::SecretStore& secrets, SignInOptions options)
    : secrets_(secrets),
      options_(std::move(options)) {
  if (!options_.now) options_.now = api::support::now_epoch_seconds;
  if (!options_.wait) options_.wait = wait_until_stopped;
}

GitHubSignIn::~GitHubSignIn() = default;

SignInProgress GitHubSignIn::start() {
  std::lock_guard worker_lock(worker_mutex_);
  {
    std::lock_guard lock(state_mutex_);
    if (progress_ && progress_->status == SignInStatus::Pending) return *progress_;
  }
  if (worker_.joinable()) {
    worker_.request_stop();
    worker_.join();
  }

  HttpResponse response;
  try {
    response = options_.sign_in(kCodePath, "client_id=" + options_.client_id);
  } catch (const TransportError& error) {
    throw GitHubError(ErrorKind::Offline, error.what());
  }
  const auto answer = parsed(response);
  if (error_in(answer) == "device_flow_disabled")
    throw GitHubError(ErrorKind::Forbidden, "GitHub sign-in isn't turned on for Holder's app.");
  if (response.status == 429) throw rate_limited(response);

  SignInProgress progress;
  std::string device_code;
  seconds interval{0};
  try {
    device_code = answer.at("device_code").get<std::string>();
    progress.user_code = answer.at("user_code").get<std::string>();
    progress.verification_url = answer.at("verification_uri").get<std::string>();
    progress.expires_at = options_.now() + answer.at("expires_in").get<long long>();
    interval = seconds(std::max(1, answer.value("interval", 5)));
  } catch (const json::exception&) {
    throw unreadable();
  }
  // It's opened in a browser, so only ever GitHub's own page.
  if (!progress.verification_url.starts_with("https://github.com/")) throw unreadable();
  progress.id = identity::uuid_v4();

  std::lock_guard lock(state_mutex_);
  progress_ = progress;
  worker_ = std::jthread([this,
                          id = progress.id,
                          device_code = std::move(device_code),
                          interval,
                          expires_at = progress.expires_at](const std::stop_token& stop) {
    try {
      wait_for_person(stop, id, device_code, interval, expires_at);
    } catch (const std::exception&) {
      finish(id, SignInStatus::Failed, "Couldn't finish signing in to GitHub.");
    }
  });
  return progress;
}

void GitHubSignIn::wait_for_person(
    const std::stop_token& stop,
    const std::string& id,
    const std::string& device_code,
    seconds interval,
    long long expires_at
) {
  const auto form = "client_id=" + options_.client_id + "&device_code=" + device_code +
                    "&grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code";
  while (true) {
    options_.wait(stop, interval);
    if (stop.stop_requested()) return;
    if (options_.now() >= expires_at)
      return finish(id, SignInStatus::Expired, "The code ran out. Start again for a new one.");

    HttpResponse response;
    try {
      response = options_.sign_in(kTokenPath, form);
    } catch (const TransportError&) {
      interval += kSlowDown;
      continue; // The code is still good, so a lost connection only delays this.
    }
    std::string error;
    if (auto tokens = tokens_in(response, error)) {
      const auto account = account_of(*tokens, stop, interval);
      if (!account) return;
      std::lock_guard lock(state_mutex_);
      if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) return;
      auto previous = load_locked();
      const bool previous_unsaved = unsaved_;
      session_ = Session{*account, std::move(*tokens), false, ++last_number_};
      try {
        save_locked();
      } catch (...) {
        // The attempt fails as a whole, leaving whoever was signed in.
        session_ = std::move(previous);
        unsaved_ = previous_unsaved;
        throw;
      }
      return finish_locked(SignInStatus::Connected, {});
    }
    if (error == "authorization_pending") continue;
    if (error == "slow_down") {
      interval = std::max(interval + kSlowDown, seconds(parsed(response).value("interval", 0)));
    } else if (error == "access_denied") {
      return finish(id, SignInStatus::Declined, "Signing in was declined on GitHub.");
    } else if (error == "expired_token") {
      return finish(id, SignInStatus::Expired, "The code ran out. Start again for a new one.");
    } else if (error.empty() && (response.status == 429 || response.status >= 500)) {
      interval += kSlowDown;
    } else {
      return finish(id, SignInStatus::Failed, "GitHub refused the sign-in.");
    }
  }
}

std::optional<Account> GitHubSignIn::account_of(
    const Tokens& tokens,
    const std::stop_token& stop,
    seconds interval
) {
  GitHubClient client(options_.api, [&] {
    return tokens.access;
  });
  const auto deadline = options_.now() + kAccountLookupSeconds;
  while (true) {
    try {
      return client.authenticated_user();
    } catch (const GitHubError& error) {
      const bool passing = error.kind == ErrorKind::Offline ||
                           error.kind == ErrorKind::RateLimited || error.status >= 500;
      if (!passing || options_.now() >= deadline) throw;
      interval = std::max(interval, seconds(error.retry_after_seconds.value_or(0)));
      if (options_.now() + interval.count() > deadline) throw; // rather than wait to fail
    }
    options_.wait(stop, interval);
    if (stop.stop_requested()) return std::nullopt;
  }
}

std::optional<GitHubSignIn::Tokens> GitHubSignIn::tokens_in(
    const HttpResponse& response,
    std::string& error
) const {
  const auto answer = parsed(response);
  error = error_in(answer);
  if (!error.empty() || response.status != 200) return std::nullopt;
  Tokens tokens;
  tokens.access = answer.value("access_token", std::string());
  tokens.refresh = answer.value("refresh_token", std::string());
  if (tokens.access.empty()) return std::nullopt;
  if (const auto lifetime = answer.value("expires_in", 0LL); lifetime > 0)
    tokens.expires_at = options_.now() + lifetime;
  return tokens;
}

std::optional<SignInProgress> GitHubSignIn::progress(std::string_view id) const {
  std::lock_guard lock(state_mutex_);
  if (!progress_ || progress_->id != id) return std::nullopt;
  return progress_;
}

bool GitHubSignIn::cancel(std::string_view id) {
  std::lock_guard worker_lock(worker_mutex_);
  std::lock_guard lock(state_mutex_);
  if (!progress_ || progress_->id != id || progress_->status != SignInStatus::Pending) return false;
  finish_locked(SignInStatus::Cancelled, {});
  worker_.request_stop();
  return true;
}

void GitHubSignIn::finish(const std::string& id, SignInStatus status, const std::string& message) {
  std::lock_guard lock(state_mutex_);
  if (progress_ && progress_->id == id && progress_->status == SignInStatus::Pending)
    finish_locked(status, message);
}

void GitHubSignIn::finish_locked(SignInStatus status, const std::string& message) {
  progress_->status = status;
  progress_->user_code.clear();
  progress_->message = message;
}

std::optional<GitHubSignIn::Session>& GitHubSignIn::load_locked() {
  if (loaded_) return session_;
  const auto stored = with_secrets([&] {
    return secrets_.get(kService, kStoredAccount);
  });
  if (stored) {
    // One that can't be read is as good as signed out: signing in again replaces it.
    const auto saved = json::parse(stored->secret, nullptr, false);
    try {
      session_ = Session{
          {saved.at("account_id").get<long long>(), saved.at("login").get<std::string>()},
          {saved.at("access_token").get<std::string>(),
           saved.at("refresh_token").get<std::string>(),
           saved.at("expires_at").get<long long>()},
          saved.at("rejected").get<bool>(),
          ++last_number_,
      };
    } catch (const json::exception&) {
      session_.reset();
    }
  }
  loaded_ = true;
  return session_;
}

void GitHubSignIn::save_locked() {
  // Until this succeeds the copy in memory is the only good one: GitHub has already replaced the
  // stored refresh token. The next use tries again.
  unsaved_ = true;
  const json saved{
      {"account_id", session_->account.id},
      {"login", session_->account.login},
      {"access_token", session_->tokens.access},
      {"refresh_token", session_->tokens.refresh},
      {"expires_at", session_->tokens.expires_at},
      {"rejected", session_->rejected},
  };
  const auto now = options_.now();
  with_secrets([&] {
    secrets_.set(kService, kStoredAccount, saved.dump(), "", now, now);
  });
  unsaved_ = false;
}

std::optional<SignedInAccount> GitHubSignIn::account() {
  std::lock_guard lock(state_mutex_);
  const auto& session = load_locked();
  if (!session) return std::nullopt;
  return SignedInAccount{session->account, session->rejected};
}

void GitHubSignIn::sign_out() {
  std::lock_guard worker_lock(worker_mutex_);
  std::lock_guard lock(state_mutex_);
  if (progress_ && progress_->status == SignInStatus::Pending) {
    finish_locked(SignInStatus::Cancelled, {});
    worker_.request_stop();
  }
  with_secrets([&] {
    secrets_.remove(kService, kStoredAccount);
  });
  session_.reset();
  loaded_ = true;
  unsaved_ = false;
}

std::string GitHubSignIn::access_token() { return access_token_for(std::nullopt); }

std::string GitHubSignIn::access_token_for(std::optional<long long> number) {
  const auto check = [&](const std::optional<Session>& session) {
    if (!session || session->rejected) throw sign_in_needed();
    if (number && session->number != *number)
      throw GitHubError(ErrorKind::Unauthorized, "The GitHub sign-in changed. Try again.");
  };
  std::lock_guard refreshing(refresh_mutex_);
  Tokens tokens;
  {
    std::lock_guard lock(state_mutex_);
    const auto& session = load_locked();
    check(session);
    if (unsaved_) save_locked();
    tokens = session->tokens;
  }
  if (tokens.expires_at == 0 || options_.now() < tokens.expires_at - kRefreshEarlySeconds)
    return tokens.access;

  std::string error = "bad_refresh_token";
  std::optional<Tokens> refreshed;
  if (!tokens.refresh.empty()) {
    HttpResponse response;
    try {
      response = options_.sign_in(
          kTokenPath,
          "client_id=" + options_.client_id +
              "&grant_type=refresh_token&refresh_token=" + tokens.refresh
      );
    } catch (const TransportError& failure) {
      throw GitHubError(ErrorKind::Offline, failure.what());
    }
    if (response.status == 429) throw rate_limited(response);
    refreshed = tokens_in(response, error);
  }

  std::lock_guard lock(state_mutex_);
  if (!session_ || session_->tokens.access != tokens.access) {
    // Signed out meanwhile, or in again.
    check(session_);
    return session_->tokens.access;
  }
  if (refreshed) {
    session_->tokens = std::move(*refreshed);
    save_locked();
    return session_->tokens.access;
  }
  // GitHub also says incorrect_client_credentials for a refresh token it doesn't know.
  if (error == "bad_refresh_token" || error == "incorrect_client_credentials") {
    session_->rejected = true;
    save_locked();
    throw sign_in_needed();
  }
  throw unreadable();
}

bool GitHubSignIn::token_refused(const std::string& token, bool second) {
  std::lock_guard lock(state_mutex_);
  if (!session_ || session_->rejected) return false;
  if (session_->tokens.access != token) return true; // replaced since it was sent
  if (!second && !session_->tokens.refresh.empty()) {
    // Refreshing settles whether the sign-in is still good, or only this token isn't.
    session_->tokens.expires_at = 1;
    return true;
  }
  session_->rejected = true;
  try {
    save_locked();
  } catch (const GitHubError& error) {
    spdlog::warn("couldn't save that GitHub refused the sign-in: {}", error.what());
  }
  return false;
}

std::optional<SignedInClient> GitHubSignIn::client(std::function<void()> before_each) {
  std::lock_guard lock(state_mutex_);
  const auto& session = load_locked();
  if (!session || session->rejected) return std::nullopt;
  return SignedInClient{
      session->account.id,
      GitHubClient(
          options_.api,
          [this, number = session->number] {
            return access_token_for(number);
          },
          [this](const std::string& token, bool second) {
            return token_refused(token, second);
          },
          std::move(before_each)
      ),
  };
}

} // namespace holder::github
