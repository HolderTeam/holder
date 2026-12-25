#pragma once

#include "github/GitHubSignIn.h"

#include <functional>

namespace holder::github {

// What the daemon's routes and its background sync share. It outlives the HTTP server.
struct GitHubSharing {
  GitHubSignIn& sign_in;
  std::function<void()> before_each = {}; // GitHubClient's
};

} // namespace holder::github
