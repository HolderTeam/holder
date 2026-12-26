// The daemon's GitHub sign-in, as what Git syncs with; see git/GitHubAccount.h.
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

// Who changes to a project with this remote are by, when they're signed in.
std::optional<git::CommitAuthor> signed_in_author(
    GitHubSignIn& sign_in,
    const std::string& remote_url
);

} // namespace holder::github
