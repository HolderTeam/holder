// Lets Git sync with GitHub as the person signed in, so that being invited to a repository is all
// anybody needs. Without a sign-in, and on every other host, Git uses the SSH keys it finds.
#pragma once

#include "git/GitCredentialProvider.h"
#include "github/GitHubSignIn.h"

#include <memory>

namespace holder::github {

// One for each thread that syncs. The sign-in must outlive it.
std::shared_ptr<git::GitCredentialProvider> sign_in_credentials(
    GitHubSignIn& sign_in,
    std::shared_ptr<git::GitCredentialProvider> others
);

} // namespace holder::github
