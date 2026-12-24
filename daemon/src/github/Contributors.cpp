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

bool same_login(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

bool is_owner(const std::string& repository, const std::string& login) {
  return same_login(repository.substr(0, repository.find('/')), login);
}

bool lets_push(const std::string& permission) {
  return holder::contract::read_push_permission(permission).can_push;
}

// Whether the account can push now, directly or through an organization. A deleted one can't.
bool can_push(GitHubClient& client, const std::string& repository, long long account_id) {
  const auto login = client.login_for(account_id);
  return login && lets_push(client.permission(repository, *login));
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

// Whether nothing else will work either until this is put right.
bool stops_everything(ErrorKind kind) {
  return kind == ErrorKind::Unauthorized || kind == ErrorKind::RateLimited ||
         kind == ErrorKind::Offline;
}

// Removes the account's devices, counting in [removal] what became of each.
void remove_devices_of(
    GitHubClient& client,
    const std::string& repository,
    long long account_id,
    const ForgetDevice& forget,
    ContributorRemoval& removal
) {
  auto owners = holder::contract::read_device_key_owners({device_keys(client, repository)});
  std::erase_if(owners, [&](const DeviceKeyOwner& owner) {
    return owner.account_id != account_id;
  });
  bool stopped = false;
  for (const auto& owner : owners) {
    auto outcome = DeviceRemoval::StillThere;
    if (!stopped) {
      try {
        outcome = remove_device(client, repository, owner.deploy_key_id, forget);
      } catch (const GitHubError& error) {
        // One key that won't go doesn't stop the others.
        removal.error = error;
        stopped = stops_everything(error.kind);
      }
    }
    if (outcome == DeviceRemoval::StillThere) {
      ++removal.devices_left;
      continue;
    }
    ++removal.devices_removed;
    if (outcome == DeviceRemoval::NotForgotten) ++removal.devices_not_forgotten;
  }
}

} // namespace

Contributors list_contributors(GitHubClient& client, const std::string& repository) {
  Contributors found;
  for (auto& account : client.collaborators(repository)) {
    const bool owner = is_owner(repository, account.login);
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
  holder::contract::LeftoverDeviceKeySearch search;
  search.keys = device_keys(client, repository);
  for (const auto& account : client.collaborators(repository))
    search.members.push_back({account.id, account.login});
  // Only candidates: an organization's team can give access too, so each account is asked about.
  auto devices = holder::contract::find_leftover_device_keys(search);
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
    if (same_login(invitation.login, login)) return InviteOutcome::AlreadyInvited;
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
  client.cancel_invitation(repository, invitation.id);
  const auto now = list_contributors(client, repository);
  if (std::ranges::find(now.invited, invitation.id, &Invitation::id) != now.invited.end())
    return CancelOutcome::StillThere;
  const bool accepted = std::ranges::any_of(now.members, [&](const Contributor& member) {
    return same_login(member.account.login, invitation.login);
  });
  return accepted ? CancelOutcome::AcceptedFirst : CancelOutcome::Cancelled;
}

DeviceRemoval remove_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const ForgetDevice& forget
) {
  // "Not found" can also mean no access, so the full list has to agree that the key is gone.
  if (!client.delete_deploy_key(repository, deploy_key_id) &&
      has_key(client, repository, deploy_key_id))
    return DeviceRemoval::StillThere;
  try {
    forget(deploy_key_id);
  } catch (const holder::contract::NotFound&) {
    // Never recorded, or another of the owner's devices removed the record first.
  } catch (const std::exception& error) {
    spdlog::warn("removed a device from {} but not its record: {}", repository, error.what());
    return DeviceRemoval::NotForgotten;
  }
  return DeviceRemoval::Removed;
}

LeftoverRemoval remove_leftover_device(
    GitHubClient& client,
    const std::string& repository,
    long long deploy_key_id,
    const ForgetDevice& forget
) {
  const auto owners = holder::contract::read_device_key_owners({device_keys(client, repository)});
  const auto device = std::ranges::find(owners, deploy_key_id, &DeviceKeyOwner::deploy_key_id);
  if (device == owners.end()) return LeftoverRemoval::Gone;
  // Access may have been given back since the owner was shown the device.
  if (!device->account_id || can_push(client, repository, *device->account_id))
    return LeftoverRemoval::Kept;
  switch (remove_device(client, repository, deploy_key_id, forget)) {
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
    const ForgetDevice& forget
) {
  ContributorRemoval removal;
  // GitHub removes by login, which can have passed to someone else: this one is theirs now.
  const auto login = client.login_for(account_id);
  removal.account_gone = !login;
  if (login) {
    if (is_owner(repository, *login)) {
      removal.status = RemovalStatus::IsOwner;
      return removal;
    }
    client.remove_collaborator(repository, *login);
    try {
      const auto now = client.collaborators(repository);
      if (std::ranges::find(now, account_id, &Account::id) != now.end()) {
        removal.status = RemovalStatus::StillThere;
        return removal;
      }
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
    remove_devices_of(client, repository, account_id, forget, removal);
  } catch (const GitHubError& error) {
    removal.error = error;
  }
  return removal;
}

} // namespace holder::github
