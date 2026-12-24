#include "github/Contributors.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <map>

namespace holder::github {
namespace {

using holder::contract::DeviceKeyOwner;

// GitHub's names ignore case, and are ASCII.
std::string lower(std::string text) {
  std::ranges::transform(text, text.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return text;
}

bool same_name(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

bool lets_push(const std::string& permission) {
  return holder::contract::read_push_permission(permission).can_push;
}

// Whether the account can push now, directly or through an organization. A deleted one can't.
bool can_push(GitHubClient& client, const std::string& repository, long long account_id) {
  return lets_push(client.account_access(repository, account_id).permission);
}

std::vector<holder::contract::RepositoryDeviceKey> device_keys(
    GitHubClient& client,
    const std::string& repository
) {
  std::vector<holder::contract::RepositoryDeviceKey> keys;
  for (const auto& key : client.deploy_keys(repository))
    keys.push_back({key.id, key.title});
  return keys;
}

bool has_key(GitHubClient& client, const std::string& repository, long long key_id) {
  const auto keys = client.deploy_keys(repository);
  return std::ranges::find(keys, key_id, &DeployKey::id) != keys.end();
}

// Whether GitHub may have done what was asked although the request failed.
bool may_have_acted(const GitHubError& error) {
  return error.kind == ErrorKind::Offline || error.status >= 500;
}

// Removes a device's record. False when the project still lists it.
bool forget_device(const DeviceRecords& records, long long deploy_key_id) {
  try {
    records.forget(deploy_key_id);
  } catch (const holder::contract::NotFound&) {
    // Never recorded, or another of the owner's devices removed the record first.
  } catch (const std::exception& error) {
    spdlog::warn("removed a device's key but not its record: {}", error.what());
    return false;
  }
  return true;
}

// Removes the account's devices, putting in [removal] what became of each.
void remove_devices_of(
    GitHubClient& client,
    const std::string& repository,
    long long account_id,
    const DeviceRecords& records,
    ContributorRemoval& removal
) {
  const auto owners = holder::contract::read_device_key_owners({device_keys(client, repository)});
  bool stopped = false;
  for (const auto& owner : owners) {
    if (owner.account_id != account_id) continue;
    auto outcome = DeviceRemoval::StillThere;
    if (!stopped) {
      try {
        outcome = remove_device(client, repository, owner.deploy_key_id, records);
      } catch (const GitHubError& error) {
        // One key that won't go doesn't stop the others.
        removal.error = error;
        stopped = stops_everything(error.kind);
      }
    }
    if (outcome == DeviceRemoval::StillThere) {
      removal.devices_left.push_back(owner.deploy_key_id);
      continue;
    }
    removal.devices_removed.push_back(owner.deploy_key_id);
    if (outcome == DeviceRemoval::NotForgotten)
      removal.devices_not_forgotten.push_back(owner.deploy_key_id);
  }

  // Then what only the project's records say is theirs.
  std::vector<holder::contract::ProjectDevice> recorded;
  try {
    recorded = records.list();
  } catch (const std::exception& error) {
    spdlog::warn("couldn't read a project's devices: {}", error.what());
  }
  for (const auto& device : recorded) {
    if (device.host_user_id != account_id) continue;
    // Another repository's key: not this one's to judge. Older records don't say which it is.
    if (device.repository && !same_name(*device.repository, repository)) continue;
    const auto id = device.deploy_key_id;
    if (std::ranges::find(removal.devices_removed, id) != removal.devices_removed.end()) continue;
    const auto key = std::ranges::find(owners, id, &DeviceKeyOwner::deploy_key_id);
    if (key == owners.end()) {
      // Removed before, but not its record.
      if (!forget_device(records, id)) removal.devices_not_forgotten.push_back(id);
    } else if (!key->account_id) {
      removal.devices_unsure.push_back(id);
    }
  }
}

} // namespace

Contributors list_contributors(GitHubClient& client, const std::string& repository) {
  Contributors found;
  // By ID: the name in the project's remote can be from before a rename.
  const auto owner_id = client.repository_owner(repository).id;
  for (auto& account : client.collaborators(repository)) {
    const bool owner = account.id == owner_id;
    found.members.push_back({std::move(account), owner});
  }
  std::ranges::sort(found.members, {}, [](const Contributor& member) {
    return std::pair(!member.owner, lower(member.account.login));
  });
  found.invited = client.invitations(repository);
  std::ranges::sort(found.invited, {}, [](const Invitation& invitation) {
    return lower(invitation.login);
  });
  return found;
}

std::vector<DeviceKeyOwner> devices_still_syncing(
    GitHubClient& client,
    const std::string& repository
) {
  auto devices = holder::contract::read_device_key_owners({device_keys(client, repository)});
  std::erase_if(devices, [](const DeviceKeyOwner& device) {
    return !device.account_id;
  });
  // Each account is asked about: someone still listed may only be able to read now, and someone
  // who isn't may have access through an organization.
  std::map<long long, bool> lost;
  for (const auto& device : devices) {
    const auto account_id = *device.account_id;
    if (lost.contains(account_id)) continue;
    try {
      lost[account_id] = !can_push(client, repository, account_id);
    } catch (const GitHubError& error) {
      if (stops_everything(error.kind)) throw;
      spdlog::warn("couldn't check an account's access to {}: {}", repository, error.what());
      lost[account_id] = false;
    }
  }
  std::erase_if(devices, [&](const DeviceKeyOwner& device) {
    return !lost.at(*device.account_id);
  });
  return devices;
}

InviteOutcome invite_contributor(
    GitHubClient& client,
    const std::string& repository,
    const std::string& login
) {
  try {
    if (lets_push(client.permission(repository, login))) return InviteOutcome::AlreadyContributor;
  } catch (const GitHubError& error) {
    // Maybe no such account: inviting finds out, and takes nothing away.
    if (error.kind != ErrorKind::NotFound) throw;
  }
  for (const auto& invitation : client.invitations(repository))
    if (same_name(invitation.login, login)) {
      if (!invitation.expired) return InviteOutcome::AlreadyInvited;
      // It's no use to them any more, and could be in the way of a new one.
      client.cancel_invitation(repository, invitation.id);
    }
  try {
    return client.invite(repository, login) == InviteResult::Invited ? InviteOutcome::Invited
                                                                     : InviteOutcome::GrantedPush;
  } catch (const GitHubError& refused) {
    if (stops_everything(refused.kind)) throw;
    // The refusal doesn't say whether the account exists. Only a clear "no" replaces it.
    bool exists = true;
    try {
      exists = client.account_exists(login);
    } catch (const GitHubError& error) {
      spdlog::warn("couldn't check whether an invited account exists: {}", error.what());
    }
    if (!exists) return InviteOutcome::NoSuchAccount;
    throw;
  }
}

CancelOutcome cancel_invitation(
    GitHubClient& client,
    const std::string& repository,
    const Invitation& invitation
) {
  try {
    client.cancel_invitation(repository, invitation.id);
  } catch (const GitHubError& error) {
    if (!may_have_acted(error)) throw;
  }
  try {
    const auto invited = client.invitations(repository);
    if (std::ranges::find(invited, invitation.id, &Invitation::id) != invited.end())
      return CancelOutcome::StillThere;
    const auto members = client.collaborators(repository);
    const bool accepted = std::ranges::any_of(members, [&](const Account& member) {
      return same_name(member.login, invitation.login);
    });
    return accepted ? CancelOutcome::AcceptedFirst : CancelOutcome::Cancelled;
  } catch (const GitHubError& error) {
    spdlog::warn("couldn't check that an invitation was cancelled: {}", error.what());
    return CancelOutcome::Unconfirmed;
  }
}

DeviceRemoval remove_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const DeviceRecords& records
) {
  // "Not found" can also mean no access, so the full list has to agree that the key is gone.
  if (!client.delete_deploy_key(repository, deploy_key_id) &&
      has_key(client, repository, deploy_key_id))
    return DeviceRemoval::StillThere;
  return forget_device(records, deploy_key_id) ? DeviceRemoval::Removed
                                               : DeviceRemoval::NotForgotten;
}

LeftoverRemoval remove_leftover_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const DeviceRecords& records
) {
  const auto owners = holder::contract::read_device_key_owners({device_keys(client, repository)});
  const auto device = std::ranges::find(owners, deploy_key_id, &DeviceKeyOwner::deploy_key_id);
  if (device == owners.end())
    return forget_device(records, deploy_key_id) ? LeftoverRemoval::Gone
                                                 : LeftoverRemoval::NotForgotten;
  // Access may have been given back since the owner was shown the device.
  if (!device->account_id || can_push(client, repository, *device->account_id))
    return LeftoverRemoval::Kept;
  switch (remove_device(client, repository, deploy_key_id, records)) {
  case DeviceRemoval::Removed:
    return LeftoverRemoval::Removed;
  case DeviceRemoval::NotForgotten:
    return LeftoverRemoval::NotForgotten;
  case DeviceRemoval::StillThere:
    break;
  }
  return LeftoverRemoval::StillThere;
}

ContributorRemoval remove_contributor(
    GitHubClient& client,
    const std::string& repository,
    long long account_id,
    const DeviceRecords& records
) {
  ContributorRemoval removal;
  // GitHub removes by login, which can have passed to someone else: this one is theirs now.
  const auto login = client.login_for(account_id);
  removal.account_gone = !login;
  if (login) {
    if (client.repository_owner(repository).id == account_id) {
      removal.status = RemovalStatus::IsOwner;
      return removal;
    }
    if (client.authenticated_user().id == account_id) {
      removal.status = RemovalStatus::IsYourself;
      return removal;
    }
    try {
      client.remove_collaborator(repository, *login);
    } catch (const GitHubError& error) {
      if (!may_have_acted(error)) throw;
      removal.error = error;
    }
    try {
      const auto now = client.collaborators(repository);
      if (std::ranges::find(now, account_id, &Account::id) != now.end()) {
        removal.status = RemovalStatus::StillThere;
        return removal;
      }
      removal.error.reset(); // it was done after all
    } catch (const GitHubError& error) {
      removal.status = RemovalStatus::Unconfirmed;
      removal.error = error;
      return removal;
    }
  }
  try {
    if (login && can_push(client, repository, account_id)) {
      removal.status = RemovalStatus::AccessElsewhere;
      return removal;
    }
    remove_devices_of(client, repository, account_id, records, removal);
  } catch (const GitHubError& error) {
    removal.error = error;
  }
  return removal;
}

} // namespace holder::github
