#include "github/SignInCredentials.h"

#include "git/GitHubAccount.h"

#include <utility>

namespace holder::github {
namespace {

class SignedInAccount final : public git::GitHubAccount {
 public:
  explicit SignedInAccount(GitHubSignIn& sign_in)
      : sign_in_(sign_in) {}

  std::optional<std::string> access_token() override {
    try {
      return sign_in_.access_token();
    } catch (const GitHubError& error) {
      // Signed out is ordinary: many people sync with an SSH key.
      if (error.kind == ErrorKind::Unauthorized) return std::nullopt;
      throw;
    }
  }

  std::optional<git::GitHubLogin> login() override {
    // Still them when GitHub wants them to sign in again.
    const auto signed_in = sign_in_.account();
    if (!signed_in) return std::nullopt;
    return git::GitHubLogin{signed_in->account.id, signed_in->account.login};
  }

 private:
  GitHubSignIn& sign_in_;
};

} // namespace

std::shared_ptr<git::GitCredentialProvider> sign_in_credentials(
    GitHubSignIn& sign_in,
    std::shared_ptr<git::GitCredentialProvider> others
) {
  return git::github_credentials(std::make_shared<SignedInAccount>(sign_in), std::move(others));
}

std::optional<git::CommitAuthor> signed_in_author(
    GitHubSignIn& sign_in,
    const std::string& remote_url
) {
  SignedInAccount account(sign_in);
  return git::github_author(account, remote_url);
}

} // namespace holder::github
