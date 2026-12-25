// The daemon's GitHub sign-in, for managing who can work on a shared project. It uses GitHub's
// device flow: the person types a short code on github.com, on any device, so it works the same in
// the desktop app and in holderctl over SSH, and needs no client secret. Git sync uses it too, for
// repositories on GitHub (see SignInCredentials.h).
#pragma once

#include "github/GitHubClient.h"
#include "privacy/SecretStore.h"

#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>

namespace holder::github {

enum class SignInStatus { Pending, Connected, Cancelled, Declined, Expired, Failed };

struct SignInProgress {
  std::string id;
  SignInStatus status = SignInStatus::Pending;
  std::string user_code; // to type at verification_url; empty once it's over
  std::string verification_url;
  long long expires_at = 0; // seconds since the Unix epoch
  std::string message; // why it failed, for the person
};

struct SignedInAccount {
  Account account;
  // GitHub no longer accepts the sign-in: it was revoked, or unused for months. Known once
  // something has asked GitHub since.
  bool needs_sign_in = false;
};

// HOLDER_GITHUB_CLIENT_ID, or the Holder GitHub App's public client ID.
std::string github_client_id();
// Where someone allows that app on their account.
std::string github_app_url();

struct SignInOptions {
  std::string client_id = github_client_id();
  SignInTransport sign_in = https_sign_in_transport();
  Transport api = https_transport();
  std::function<long long()> now = {}; // seconds since the Unix epoch; the system clock by default
  // Waits between checks, returning early once stopped; tests replace it.
  std::function<void(std::stop_token, std::chrono::seconds)> wait = {};
};

// Safe to use from several threads. The store must outlive it.
class GitHubSignIn {
 public:
  explicit GitHubSignIn(privacy::SecretStore& secrets, SignInOptions options = {});
  ~GitHubSignIn();
  GitHubSignIn(const GitHubSignIn&) = delete;
  GitHubSignIn& operator=(const GitHubSignIn&) = delete;

  // Asks GitHub for a code and waits in the background for the person to enter it. An attempt
  // still waiting is returned as it is. Throws GitHubError when there's no code to show.
  SignInProgress start();
  // The latest attempt, if it's this one.
  std::optional<SignInProgress> progress(std::string_view id) const;
  bool cancel(std::string_view id);

  std::optional<SignedInAccount> account();
  // Forgets the sign-in on this device. GitHub keeps the authorization until the person removes
  // it in their settings: revoking it takes the App's secret, which Holder doesn't ship.
  void sign_out();

  // A token that's good now, refreshed if need be. Throws GitHubError: Unauthorized when the
  // person has to sign in again. Only others wanting a token wait for a refresh.
  std::string access_token();
  // A client for this sign-in only, or nothing when there's none to use: once the person signs
  // out, or in again, its requests are Unauthorized, so what was started as one account never
  // goes on as another. [before_each] is GitHubClient's.
  std::optional<SignedInClient> client(std::function<void()> before_each = {});

 private:
  struct Tokens {
    std::string access;
    std::string refresh; // empty when the access token doesn't expire
    long long expires_at = 0; // 0 for never
  };
  struct Session {
    Account account;
    Tokens tokens;
    bool rejected = false;
    long long number = 0; // tells one sign-in from the next while the daemon runs
  };

  std::optional<Tokens> tokens_in(const HttpResponse& response, std::string& error) const;
  void wait_for_person(
      const std::stop_token& stop,
      const std::string& id,
      const std::string& device_code,
      std::chrono::seconds interval,
      long long expires_at
  );
  // Whose tokens these are, or nothing once stopped. The code is spent by now, so a passing
  // problem is waited out rather than making the person start again.
  std::optional<Account> account_of(
      const Tokens& tokens,
      const std::stop_token& stop,
      std::chrono::seconds interval
  );
  // As access_token, but only for the sign-in with this number, if one is given.
  std::string access_token_for(std::optional<long long> number);
  void finish(const std::string& id, SignInStatus status, const std::string& message = {});
  void finish_locked(SignInStatus status, const std::string& message);
  // Told that GitHub didn't accept [token]; returns whether to try with another.
  bool token_refused(const std::string& token, bool second);
  std::optional<Session>& load_locked();
  void save_locked();

  privacy::SecretStore& secrets_;
  SignInOptions options_;
  // Held to start or stop the worker, and never while holding state_mutex_.
  std::mutex worker_mutex_;
  // Held while refreshing, before state_mutex_: a refresh token works once, so two callers can't
  // both use it.
  std::mutex refresh_mutex_;
  mutable std::mutex state_mutex_;
  bool loaded_ = false;
  bool unsaved_ = false;
  std::optional<Session> session_;
  long long last_number_ = 0;
  std::optional<SignInProgress> progress_;
  std::jthread worker_; // last, so it stops before what it uses is gone
};

} // namespace holder::github
