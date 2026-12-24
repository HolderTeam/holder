#pragma once

#include "github/DeviceKeys.h"
#include "github/DeviceRequestMonitor.h"
#include "github/GitHubSignIn.h"
#include "github/SharingSettings.h"

#include <functional>

namespace holder::github {

// What the daemon's routes share with its background check: one sign-in, one set of choices and one
// list of requests. Everything here outlives the HTTP server.
struct GitHubSharing {
  GitHubSignIn& sign_in;
  SharingSettings& settings;
  DeviceRequestMonitor& requests;
  DeviceKeys& keys;
  std::function<void()> before_each = {}; // GitHubClient's
};

} // namespace holder::github
