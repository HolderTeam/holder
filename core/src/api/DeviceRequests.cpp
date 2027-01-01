// The contract's device request operations (contract/interface/messages/device_requests.py): the
// text and issues a device asks with, and the rules for adding it. None of them needs a context or
// talks to the Git host.
#include "api/Contract.h"

#include "identity/Uuid.h"
#include "message/DeviceRequestText.h"
#include "message/SshPublicKey.h"
#include "text/Ascii.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

using holder::message::DeviceRequestTextStatus;

DeviceRequest to_contract(const holder::message::DeviceRequest& request) {
  return {request.public_key, request.device_name, request.repository};
}

holder::message::DeviceRequest checked(const DeviceRequest& request) {
  return holder::message::checked({request.public_key, request.device_name, request.repository});
}

holder::message::DeviceRequest checked_argument(const DeviceRequest& request) {
  try {
    return checked(request);
  } catch (const holder::message::MessageInvalid& error) {
    throw InvalidArgument(std::string("That device request can't be used: ") + error.what() + ".");
  }
}

void require_repository(const std::string& repository) {
  if (!holder::message::is_repository(repository))
    throw InvalidArgument("The repository must be owner/repo.");
}

DeviceRequestReadingStatus to_contract(DeviceRequestTextStatus status) {
  switch (status) {
  case DeviceRequestTextStatus::Found:
    return DeviceRequestReadingStatus::Found;
  case DeviceRequestTextStatus::NoKey:
    return DeviceRequestReadingStatus::NoKey;
  case DeviceRequestTextStatus::Ambiguous:
    return DeviceRequestReadingStatus::Ambiguous;
  case DeviceRequestTextStatus::Incomplete:
    return DeviceRequestReadingStatus::Incomplete;
  case DeviceRequestTextStatus::InvalidDetails:
    break;
  }
  return DeviceRequestReadingStatus::InvalidDetails;
}

// Hosts' repository names ignore case.
bool same_repository(const std::string& a, const std::string& b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
    return holder::text::ascii::to_lower(x) == holder::text::ascii::to_lower(y);
  });
}

bool same_request(
    const holder::message::DeviceRequest& a,
    const holder::message::DeviceRequest& b
) {
  return a.public_key == b.public_key && a.device_name == b.device_name &&
         a.repository == b.repository;
}

bool can_push(const std::string& permission) {
  return permission == "admin" || permission == "write";
}

DeviceRequestVerdictDecision decide(const DeviceRequestCheck& check) {
  using enum DeviceRequestVerdictDecision;
  std::optional<holder::message::DeviceRequest> shown;
  try {
    shown = checked(check.shown_request);
  } catch (const holder::message::MessageInvalid&) {
    return Unreadable;
  }
  if (shown->repository && !same_repository(*shown->repository, check.repository))
    return Unreadable;

  const auto now = holder::message::read_device_request(check.issue.body);
  const bool labelled = std::ranges::find(
                            check.issue.labels,
                            holder::message::kDeviceRequestLabel
                        ) != check.issue.labels.end();
  if (!check.issue.open || !labelled || check.issue.author_id != check.shown_author_id ||
      !now.request || !same_request(*now.request, *shown))
    return Changed;

  if (check.automatic) {
    if (!check.edited) return Unconfirmed;
    if (*check.edited) return Edited;
  }
  if (!check.permission) return Unconfirmed;
  return can_push(*check.permission) ? Approve : NotAllowed;
}

DeviceKeyOwner owner_of(const RepositoryDeviceKey& key) {
  DeviceKeyOwner owner;
  owner.deploy_key_id = key.deploy_key_id;
  if (auto title = holder::message::read_device_key_title(key.title)) {
    owner.account_id = title->account.id;
    owner.login = std::move(title->account.login);
    owner.device_name = std::move(title->device_name);
  }
  return owner;
}

} // namespace

DeviceRequestReading read_device_request_text(const DeviceRequestText& request) {
  const auto found = holder::message::read_device_request(request.text);
  DeviceRequestReading reading;
  reading.status = to_contract(found.status);
  if (found.request) reading.request = to_contract(*found.request);
  return reading;
}

DeviceRequestIssueText write_device_request_issue(const DeviceRequest& request) {
  const auto tidy = checked_argument(request);
  DeviceRequestIssueText issue;
  issue.text = holder::message::device_request_text(tidy);
  issue.title = "Device access request: " + tidy.device_name.value_or("a device");
  issue.body = issue.text + "\nRequest ID: " + holder::identity::uuid_v4() +
               "\n\nSent by Holder. The repository's owner adds the device from their Holder.";
  issue.label = holder::message::kDeviceRequestLabel;
  return issue;
}

DeviceRequestVerdict check_device_request(const DeviceRequestCheck& check) {
  require_repository(check.repository);
  return {decide(check)};
}

PushPermission read_push_permission(std::string permission) { return {can_push(permission)}; }

DeviceKeyDescription describe_device_key(const DeviceKeyDescriptionRequest& request) {
  const auto tidy = checked_argument(request.request);
  require_repository(request.repository);
  std::optional<holder::message::KeyAccount> account;
  if (request.account) {
    if (request.account->account_id < 1 || !holder::message::is_login(request.account->login))
      throw InvalidArgument("The account must be the Git host's ID and login for it.");
    account = {request.account->account_id, request.account->login};
  }
  return {
      holder::message::device_key_title(request.repository, tidy.device_name, account),
      holder::message::ssh_key_fingerprint(tidy.public_key),
  };
}

std::vector<DeviceKeyOwner> read_device_key_owners(const RepositoryDeviceKeys& request) {
  std::vector<DeviceKeyOwner> owners;
  owners.reserve(request.keys.size());
  std::ranges::transform(request.keys, std::back_inserter(owners), owner_of);
  return owners;
}

std::vector<DeviceKeyOwner> find_leftover_device_keys(const LeftoverDeviceKeySearch& request) {
  auto owners = read_device_key_owners({request.keys});
  std::erase_if(owners, [&](const DeviceKeyOwner& owner) {
    return !owner.account_id ||
           std::ranges::find(request.members, *owner.account_id, &GitHostAccount::account_id) !=
               request.members.end();
  });
  return owners;
}

} // namespace holder::contract
