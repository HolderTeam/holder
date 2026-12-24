// Asking a repository's owner to add this device, for someone who can push but can't add a key.
#pragma once

#include "api/Contract.h"
#include "github/DeviceKeys.h"
#include "github/GitHubClient.h"

#include <cstdint>
#include <optional>
#include <string>

namespace holder::github {

enum class AccessStatus {
  NotAsked,
  Waiting,
  // Its issue was closed as completed. Whoever filed an issue can close it too, so only syncing
  // proves that the owner added the device.
  Added,
  Declined,
};

struct AccessRequest {
  AccessStatus status = AccessStatus::NotAsked;
  std::optional<std::int32_t> issue_number;
};

// How this device's last request stands. Asks GitHub nothing when it hasn't asked.
AccessRequest access_request(
    GitHubClient& client,
    const std::string& repository,
    const DeviceKeys& keys
);

// What this device asks the repository's owner, making its key if needed.
holder::contract::DeviceRequest device_request_for(
    const std::string& repository,
    const std::string& device_name,
    DeviceKeys& keys
);

// Files the request as an issue, unless this account has one open for this key already, as after
// an answer that was lost. Throws GitHubError.
AccessRequest request_access(
    GitHubClient& client,
    const std::string& repository,
    const std::string& device_name,
    DeviceKeys& keys
);

} // namespace holder::github
