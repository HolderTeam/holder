// Lets Git sync with GitHub as the person signed in there, so that being invited to a repository
// is all anybody needs. Without a sign-in, and on every other host, Git uses the keys it has.
#pragma once

#include "git/CommitAuthor.h"
#include "git/GitCredentialProvider.h"

#include <memory>
#include <optional>
#include <string>

namespace holder::git {

struct GitHubLogin {
  long long id = 0;
  std::string login;
};

// The GitHub account signed in on this device, as its host keeps it. Called from any thread.
class GitHubAccount {
 public:
  virtual ~GitHubAccount() = default; // LCOV_EXCL_LINE

  // A token that works now, or nothing without a sign-in to use. May wait for GitHub.
  virtual std::optional<std::string> access_token() = 0;

  // Who is signed in, or nothing. Asked for every commit, so it answers without waiting.
  virtual std::optional<GitHubLogin> login() = 0;
};

// owner/repo from a remote on github.com, or nothing for any other host.
std::optional<std::string> github_repository(const std::string& remote_url);

// Uses the account for repositories on GitHub, then [others]. One for each thread that syncs.
std::shared_ptr<GitCredentialProvider> github_credentials(
    std::shared_ptr<GitHubAccount> account,
    std::shared_ptr<GitCredentialProvider> others
);

// The person signed in, as the author of changes to a project on GitHub, so that the others can see
// who made them, or to one that isn't anywhere yet, for when it's shared. The address is the one
// GitHub gives accounts for this: it links to them without showing their own. Nothing for projects
// on another host, or when nobody is signed in.
std::optional<CommitAuthor> github_author(GitHubAccount& account, const std::string& remote_url);

} // namespace holder::git
