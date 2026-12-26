// Lets Git sync with GitHub as the person signed in, so that being invited to a repository is all
// anybody needs. Without a sign-in, and on every other host, Git uses the SSH keys it finds.
#pragma once

#include "git/CommitAuthor.h"
#include "git/GitCredentialProvider.h"
#include "github/GitHubSignIn.h"

#include <memory>
#include <optional>
#include <string>

namespace holder::github {

// One for each thread that syncs. The sign-in must outlive it.
std::shared_ptr<git::GitCredentialProvider> sign_in_credentials(
    GitHubSignIn& sign_in,
    std::shared_ptr<git::GitCredentialProvider> others
);

// The person signed in, as the author of changes to a project on GitHub, so that the others can see
// who made them, or to one that isn't anywhere yet, for when it's shared. The address is the one
// GitHub gives accounts for this: it links to them without showing their own. Nothing for projects
// on another host, or when nobody is signed in.
std::optional<git::CommitAuthor> signed_in_author(
    GitHubSignIn& sign_in,
    const std::string& remote_url
);

} // namespace holder::github
