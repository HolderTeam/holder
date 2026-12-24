#include "github/DeviceApproval.h"

#include "core/ActivityTracker.h"
#include "message/DeviceRequestText.h"

#include <algorithm>
#include <chrono>
#include <optional>

namespace holder::github {
namespace {

using Decision = holder::contract::DeviceRequestVerdictDecision;

// The account a key's title names, if it names one.
std::optional<long long> account_of(const DeployKey& key) {
  return holder::contract::read_device_key_owners({{{key.id, key.title}}}).front().account_id;
}

long long now_seconds() {
  using namespace std::chrono;
  return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

} // namespace

Approval approve_device(
    GitHubClient& client,
    const ShownRequest& shown,
    bool automatic,
    const RecordDevice& record
) {
  const auto repository = client.repository_info(shown.repository).name;
  const auto issue = client.issue(repository, shown.issue_number);
  holder::contract::DeviceRequestCheck check;
  // Core compares names, so it's given the one the request uses if that's this repository too.
  const auto& asked = shown.request.repository;
  check.repository = asked && client.same_repository(*asked, repository) ? *asked : repository;
  check.shown_author_id = shown.author_id;
  check.shown_request = shown.request;
  check.issue = {issue.author.id, issue.open && !issue.pull_request, issue.labels, issue.body};
  check.automatic = automatic;
  if (automatic) check.edited = client.issue_edited(repository, shown.issue_number);
  // By ID: a login can have passed to someone else since.
  const auto [login, permission] = client.account_access(repository, shown.author_id);
  check.permission = permission;

  Approval approval;
  approval.login = login.value_or("");
  approval.decision = holder::contract::check_device_request(check).decision;
  if (approval.decision != Decision::Approve) return approval;
  // From here on, a daemon started with --idle-exit must not stop half-way. Checking doesn't
  // count, or one that checks now and then would never be idle.
  const auto activity_scope = holder::core::activity().begin();

  const auto key = holder::contract::describe_device_key(
      {shown.request, repository, holder::contract::GitHostAccount{shown.author_id, *login}}
  );
  const auto added_by = client.authenticated_user().login;
  auto added = client.add_deploy_key(repository, key.title, shown.request.public_key);
  std::optional<long long> replaced;
  if (!automatic && added.existing && !added.existing->read_only && !account_of(*added.existing)) {
    // If adding it again fails, the request is still open to retry.
    replaced = added.id;
    added = client.replace_deploy_key(repository, added.id, key.title, shown.request.public_key);
  }
  if (added.existing &&
      (added.existing->read_only || account_of(*added.existing) != shown.author_id)) {
    approval.status = ApprovalStatus::KeyConflict;
    return approval;
  }

  holder::contract::ProjectDevice device;
  device.deploy_key_id = added.id;
  device.key_fingerprint = key.key_fingerprint;
  device.repository = repository;
  device.device_name = shown.request.device_name;
  device.host_user_id = shown.author_id;
  device.host_login = *login;
  device.request_number = shown.issue_number;
  device.added_at = now_seconds();
  device.added_by = added_by;
  try {
    record(device, replaced);
  } catch (const std::exception& error) {
    // The issue stays open, so approving again finds the key and records it.
    approval.status = ApprovalStatus::AddedNotRecorded;
    approval.error = error.what();
    return approval;
  }

  try {
    // The device's name is the requester's text, so it isn't repeated in the owner's comment.
    client.close_issue(
        repository,
        shown.issue_number,
        "Added this device for " + *login + ". It can sync now.",
        true
    );
    approval.status = ApprovalStatus::Added;
  } catch (const GitHubError& error) {
    approval.status = ApprovalStatus::AddedNotClosed;
    approval.error = error.what();
    approval.not_closed = error;
  }
  return approval;
}

DeclineOutcome decline_device(
    GitHubClient& client,
    const std::string& repository,
    std::int32_t issue_number,
    const std::optional<holder::contract::DeviceRequest>& shown
) {
  const auto issue = client.issue(repository, issue_number);
  if (!issue.open || issue.pull_request ||
      std::ranges::find(issue.labels, holder::message::kDeviceRequestLabel) == issue.labels.end())
    return DeclineOutcome::NotOpen;
  // It may have been approved on another device, or added without the request being closed. The
  // issue may ask for another key by now, so both that and the one the owner saw count.
  const auto now = holder::contract::read_device_request_text({issue.body}).request;
  const auto keys = client.deploy_keys(repository);
  for (const auto& request : {shown, now})
    if (request && std::ranges::any_of(keys, [&](const DeployKey& key) {
          return same_key(key.key, request->public_key);
        }))
      return DeclineOutcome::HasAccess;
  client.close_issue(repository, issue_number, "Not added.", false);
  return DeclineOutcome::Declined;
}

} // namespace holder::github
