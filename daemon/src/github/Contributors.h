// Who can work on a shared project's repository, and taking that access away: inviting people,
// removing them with their devices, and removing one device.
#pragma once

#include "api/Contract.h"
#include "github/GitHubClient.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace holder::github {

struct Contributor {
  Account account;
  bool owner = false; // of the repository, who can't be removed
};

struct Contributors {
  std::vector<Contributor> members; // the owner first, then by login
  std::vector<Invitation> invited; // not accepted yet, by login
};

Contributors list_contributors(GitHubClient& client, const std::string& repository);

// Keys Holder added for accounts that can't push any more, so their devices can still sync though
// their people can't. Leaves out any account GitHub couldn't answer for, and keys added by hand.
std::vector<holder::contract::DeviceKeyOwner> devices_still_syncing(
    GitHubClient& client,
    const std::string& repository
);

enum class InviteOutcome {
  Invited,
  AlreadyInvited, // and hasn't accepted yet; no second invitation was sent
  AlreadyContributor, // can push already, so was left alone: inviting would change their role
  GrantedPush, // had access without push, and GitHub gave it at once
  NoSuchAccount,
};

InviteOutcome invite_contributor(
    GitHubClient& client,
    const std::string& repository,
    const std::string& login
);

enum class CancelOutcome { Cancelled, AcceptedFirst, StillThere };

CancelOutcome cancel_invitation(
    GitHubClient& client,
    const std::string& repository,
    const Invitation& invitation
);

// Removes a device's record from its project, by its deploy key's ID. It may throw
// holder::contract::NotFound when there's none.
using ForgetDevice = std::function<void(long long deploy_key_id)>;

enum class DeviceRemoval {
  Removed,
  NotForgotten, // it can't sync any more, but the project still lists it: remove it again to finish
  StillThere, // GitHub didn't delete its key
};

// Deletes a device's key from the repository, then its record.
DeviceRemoval remove_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const ForgetDevice& forget
);

enum class LeftoverRemoval {
  Removed,
  NotForgotten,
  StillThere,
  Kept, // its account can push again, or the key names no account
  Gone, // the repository doesn't have the key any more
};

// Removes a device from devices_still_syncing, if its account still can't push.
LeftoverRemoval remove_leftover_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const ForgetDevice& forget
);

enum class RemovalStatus {
  Removed,
  IsOwner, // nothing changed
  StillThere, // GitHub was asked, but still lists them
  AccessElsewhere, // removed, but can still push through an organization, so keeps their devices
  Unconfirmed, // GitHub was asked, but whether they're gone couldn't be read
};

struct ContributorRemoval {
  RemovalStatus status = RemovalStatus::Removed;
  bool account_gone = false; // there was no one to remove, only their devices
  int devices_removed = 0;
  int devices_left = 0; // that can still sync
  int devices_not_forgotten = 0; // of those removed, how many the project still lists
  // Why it's unconfirmed, or why their devices couldn't all be checked or removed.
  std::optional<GitHubError> error;
};

// Removes a contributor, then the keys of their devices and nobody else's. Throws GitHubError only
// when nothing has changed; from then on, what happened is in the result.
ContributorRemoval remove_contributor(
    GitHubClient& client,
    const std::string& repository,
    long long account_id,
    const ForgetDevice& forget
);

} // namespace holder::github
