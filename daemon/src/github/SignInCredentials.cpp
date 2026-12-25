#include "github/SignInCredentials.h"

#include "github/GitHubClient.h"

#include <git2.h>
#include <spdlog/spdlog.h>

#include <string>
#include <string_view>
#include <utility>

namespace holder::github {
namespace {

constexpr std::string_view kGitHub = "https://github.com/";

class SignInCredentials final : public git::GitCredentialProvider {
 public:
  SignInCredentials(GitHubSignIn& sign_in, std::shared_ptr<git::GitCredentialProvider> others)
      : sign_in_(sign_in),
        others_(std::move(others)) {}

  void begin_operation() override {
    token_.clear();
    others_->begin_operation();
  }

  std::optional<std::string> signed_in_url(const std::string& url) override {
    const auto repository = github_repository(url);
    if (!repository) return std::nullopt;
    try {
      token_ = sign_in_.access_token();
    } catch (const GitHubError& error) {
      // Signed out is ordinary: many people sync with an SSH key.
      if (error.kind != ErrorKind::Unauthorized)
        spdlog::warn("couldn't use the GitHub sign-in to sync: {}", error.what());
      return std::nullopt;
    } catch (const std::exception& error) {
      spdlog::warn("couldn't use the GitHub sign-in to sync: {}", error.what());
      return std::nullopt;
    }
    return std::string(kGitHub) + *repository + ".git";
  }

  bool acquire(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) override {
    if (!token_.empty() && (allowed_types & GIT_CREDENTIAL_USERPASS_PLAINTEXT) != 0U &&
        std::string_view(url ? url : "").starts_with(kGitHub)) {
      // Offered once: GitHub asking again means that it refused it.
      const auto token = std::exchange(token_, {});
      return git_credential_userpass_plaintext_new(out, "x-access-token", token.c_str()) == 0;
    }
    return others_->acquire(out, url, username_from_url, allowed_types);
  }

 private:
  GitHubSignIn& sign_in_;
  std::shared_ptr<git::GitCredentialProvider> others_;
  std::string token_;
};

} // namespace

std::shared_ptr<git::GitCredentialProvider> sign_in_credentials(
    GitHubSignIn& sign_in,
    std::shared_ptr<git::GitCredentialProvider> others
) {
  return std::make_shared<SignInCredentials>(sign_in, std::move(others));
}

std::optional<git::CommitAuthor> signed_in_author(
    GitHubSignIn& sign_in,
    const std::string& remote_url
) {
  if (!remote_url.empty() && !github_repository(remote_url)) return std::nullopt;
  // Still them when GitHub wants them to sign in again.
  const auto signed_in = sign_in.account();
  if (!signed_in) return std::nullopt;
  const auto& account = signed_in->account;
  return git::CommitAuthor{
      account.login,
      std::to_string(account.id) + "+" + account.login + "@users.noreply.github.com",
  };
}

} // namespace holder::github
