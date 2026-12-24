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
  AlreadyInvited, // and can still accept; no second invitation was sent
  AlreadyContributor, // can push already, so was left alone: inviting would change their role
  GrantedPush, // had access without push, and GitHub gave it at once
  NoSuchAccount,
};

InviteOutcome invite_contributor(
    GitHubClient& client,
    const std::string& repository,
    const std::string& login
);

enum class CancelOutcome {
  Cancelled,
  AcceptedFirst,
  StillThere,
  Unconfirmed, // GitHub was asked, but whether it's gone couldn't be read
};

CancelOutcome cancel_invitation(
    GitHubClient& client,
    const std::string& repository,
    const Invitation& invitation
);

// The project's own records of its devices. Anyone who can push can write one, so a record is
// never reason enough to delete a key.
struct DeviceRecords {
  std::function<std::vector<holder::contract::ProjectDevice>()> list;
  // Removes one by its deploy key's ID. It may throw holder::contract::NotFound.
  std::function<void(long long deploy_key_id)> forget;
};

struct Device {
  long long deploy_key_id = 0;
  // The key's on GitHub, or none when only the project still lists the device.
  std::optional<std::string> title;
  std::optional<std::string> key_fingerprint;
  std::optional<std::string> login;
  std::optional<std::string> device_name;
  std::optional<long long> added_at; // from the project's record
};

struct Devices {
  std::vector<Device> devices; // that can sync first, each part by login and name
  bool records_unread = false;
};

// The devices Holder added to the repository: the keys it titled or the project records, then
// records left after their key has gone. A key's own words are used over its record's. Leaves out
// other keys, and records that say they're for another repository.
Devices list_devices(
    GitHubClient& client,
    const std::string& repository,
    const DeviceRecords& records
);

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
    const DeviceRecords& records
);

enum class LeftoverRemoval {
  Removed,
  NotForgotten,
  StillThere,
  Kept, // its account can push again, or the key names no account
  Gone, // the repository didn't have the key any more; its record is removed too
};

// Removes a device from devices_still_syncing, if its account still can't push.
LeftoverRemoval remove_leftover_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const DeviceRecords& records
);

enum class RemovalStatus {
  Removed,
  IsOwner, // nothing changed
  IsYourself, // nothing changed: the signed-in account would lose its own access
  StillThere, // GitHub was asked, but still lists them
  AccessElsewhere, // removed, but can still push through an organization, so keeps their devices
  Unconfirmed, // GitHub was asked, but whether they're gone couldn't be read
};

struct ContributorRemoval {
  RemovalStatus status = RemovalStatus::Removed;
  bool account_gone = false; // there was no one to remove, only their devices
  // Their devices, by deploy key ID.
  std::vector<long long> devices_removed;
  std::vector<long long> devices_left; // that can still sync
  // That can't sync any more, but that the project still lists: removing the person again, or the
  // device, finishes it.
  std::vector<long long> devices_not_forgotten;
  // That the project lists as theirs and that can still sync, but whose keys don't say so on
  // GitHub. They're left for the owner to look at.
  std::vector<long long> devices_unsure;
  // The project's records couldn't be read, so there may be devices of theirs that only those
  // name, and that can still sync.
  bool records_unread = false;
  // What went wrong, when it's unconfirmed or their devices couldn't all be checked or removed.
  std::optional<GitHubError> error;
};

// Removes a contributor, then the keys of their devices and nobody else's. Repeating it finishes
// one that was only partly done. Throws GitHubError only when nothing has changed; from then on,
// what happened is in the result.
ContributorRemoval remove_contributor(
    GitHubClient& client,
    const std::string& repository,
    long long account_id,
    const DeviceRecords& records
);

} // namespace holder::github
