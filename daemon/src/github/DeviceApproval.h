#pragma once

#include "api/Contract.h"
#include "github/GitHubClient.h"

#include <cstdint>
#include <functional>
#include <string>

namespace holder::github {

// A device request filed as an issue, as the owner was shown it.
struct ShownRequest {
  std::string repository;
  std::int32_t issue_number = 0;
  long long author_id = 0;
  holder::contract::DeviceRequest request;
};

enum class ApprovalStatus {
  Added,
  NotAdded, // the decision says why; nothing changed
  KeyConflict, // the key is already on the repository, but read-only or for someone else
  AddedNotRecorded, // the key works, but the project doesn't list it: approve again to finish
  AddedNotClosed, // added and recorded, but the issue is still open: approve again to finish
};

struct Approval {
  ApprovalStatus status = ApprovalStatus::NotAdded;
  holder::contract::DeviceRequestVerdictDecision decision =
      holder::contract::DeviceRequestVerdictDecision::Unconfirmed;
  std::string login; // the requester's login now, when known
  std::string error; // what stopped an approval that was only partly done
};

// Writes an added device's record in its project.
using RecordDevice = std::function<void(const holder::contract::ProjectDevice&)>;

// Adds the device in [shown] if Core's rules allow it, checking everything with GitHub again, then
// records it and closes the issue. [automatic] is for approving without the owner looking.
// Repeating an approval that was interrupted finishes it, without adding a second key. Throws
// GitHubError when a check or adding the key fails.
Approval approve_device(
    GitHubClient& client,
    const ShownRequest& shown,
    bool automatic,
    const RecordDevice& record
);

// Closes the request without adding anything.
void decline_device(GitHubClient& client, const std::string& repository, std::int32_t issue_number);

} // namespace holder::github
