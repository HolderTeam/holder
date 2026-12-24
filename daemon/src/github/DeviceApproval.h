#pragma once

#include "api/Contract.h"
#include "github/GitHubClient.h"

#include <cstdint>
#include <functional>
#include <optional>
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
  // The key is already on the repository, but read-only or for someone else; or, when automatic,
  // it was added by hand, and only the owner can say whose it is.
  KeyConflict,
  AddedNotRecorded, // the key works, but the project doesn't list it: approve again to finish
  AddedNotClosed, // added and recorded, but the issue is still open: approve again to finish
};

struct Approval {
  ApprovalStatus status = ApprovalStatus::NotAdded;
  holder::contract::DeviceRequestVerdictDecision decision =
      holder::contract::DeviceRequestVerdictDecision::Unconfirmed;
  std::string login; // the requester's login now, when known
  std::string error; // what stopped an approval that was only partly done
  std::optional<GitHubError> not_closed; // the same, when GitHub didn't close the issue
};

// Writes an added device's record in its project. When its key took the place of one that was
// already there, that key's ID is given too, and its record, if it has one, is to be removed.
using RecordDevice = std::function<
    void(const holder::contract::ProjectDevice&, std::optional<long long> replaced_key_id)>;

// Adds the device in [shown] if Core's rules allow it, checking everything with GitHub again, then
// records it and closes the issue. [automatic] is for approving without the owner looking.
// Repeating an approval that was interrupted finishes it, without adding a second key. Throws
// GitHubError when a check or adding the key fails.
//
// If the key is already on the repository under a title that names no account, such as one added by
// hand, it's added again under this account's: removing a person finds their devices by title. An
// automatic approval leaves that to the owner, as anyone can ask with a key they've seen.
//
// The repository can have been renamed since the request was filed, or since [shown] was read.
Approval approve_device(
    GitHubClient& client,
    const ShownRequest& shown,
    bool automatic,
    const RecordDevice& record
);

// Adds a device whose request reached the owner some other way, such as in a file. GitHub can't say
// whose it is, so the owner does: [account_id] is a contributor, or nothing when it's nobody's
// there. The decision is Unreadable for another repository's request, and NotAllowed when that
// account can't push. Throws GitHubError.
Approval add_sent_device(
    GitHubClient& client,
    const std::string& project_repository,
    const holder::contract::DeviceRequest& request,
    std::optional<long long> account_id,
    const RecordDevice& record
);

enum class DeclineOutcome {
  Declined,
  NotOpen, // it was dealt with since, or isn't a device request; nothing changed
  HasAccess, // the device's key is on the repository, so it was left open: remove the device first
};

// Closes a request without adding anything, once GitHub shows that its device wasn't added. [shown]
// is the request as the owner saw it, if it could be read. Throws GitHubError.
DeclineOutcome decline_device(
    GitHubClient& client,
    const std::string& repository,
    std::int32_t issue_number,
    const std::optional<holder::contract::DeviceRequest>& shown
);

} // namespace holder::github
