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

// Adds a device's key and records it, for the account it belongs to when that's known. [retitle]
// lets it take the place of the same key under a title that names nobody.
void add_key(
    GitHubClient& client,
    const std::string& repository,
    const holder::contract::DeviceRequest& request,
    const std::optional<holder::contract::GitHostAccount>& account,
    std::optional<std::int32_t> request_number,
    bool retitle,
    const RecordDevice& record,
    Approval& approval
) {
  const auto key = holder::contract::describe_device_key({request, repository, account});
  const auto added_by = client.authenticated_user().login;
  auto added = client.add_deploy_key(repository, key.title, request.public_key);
  std::optional<long long> replaced;
  if (retitle && account && added.existing && !added.existing->read_only &&
      !account_of(*added.existing)) {
    // If adding it again fails, the request can still be tried again.
    replaced = added.id;
    added = client.replace_deploy_key(repository, added.id, key.title, request.public_key);
  }
  const auto owner = account ? std::optional(account->account_id) : std::nullopt;
  if (added.existing && (added.existing->read_only || account_of(*added.existing) != owner)) {
    approval.status = ApprovalStatus::KeyConflict;
    return;
  }

  holder::contract::ProjectDevice device;
  device.deploy_key_id = added.id;
  device.key_fingerprint = key.key_fingerprint;
  device.repository = repository;
  device.device_name = request.device_name;
  if (account) {
    device.host_user_id = account->account_id;
    device.host_login = account->login;
  }
  device.request_number = request_number;
  device.added_at = now_seconds();
  device.added_by = added_by;
  try {
    record(device, replaced);
    approval.status = ApprovalStatus::Added;
  } catch (const std::exception& error) {
    // Trying again finds the key and records it.
    approval.status = ApprovalStatus::AddedNotRecorded;
    approval.error = error.what();
  }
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

  add_key(
      client,
      repository,
      shown.request,
      holder::contract::GitHostAccount{shown.author_id, *login},
      shown.issue_number,
      !automatic,
      record,
      approval
  );
  if (approval.status != ApprovalStatus::Added) return approval;

  try {
    // The device's name is the requester's text, so it isn't repeated in the owner's comment.
    client.close_issue(
        repository,
        shown.issue_number,
        "Added this device for " + *login + ". It can sync now.",
        true
    );
  } catch (const GitHubError& error) {
    approval.status = ApprovalStatus::AddedNotClosed;
    approval.error = error.what();
    approval.not_closed = error;
  }
  return approval;
}

Approval add_sent_device(
    GitHubClient& client,
    const std::string& project_repository,
    const holder::contract::DeviceRequest& request,
    std::optional<long long> account_id,
    const RecordDevice& record
) {
  const auto repository = client.repository_info(project_repository).name;
  Approval approval;
  if (request.repository && !client.same_repository(*request.repository, repository)) {
    approval.decision = Decision::Unreadable;
    return approval;
  }
  std::optional<holder::contract::GitHostAccount> account;
  if (account_id) {
    const auto [login, permission] = client.account_access(repository, *account_id);
    approval.login = login.value_or("");
    // Theirs would stay on after them, as nothing would find it when they're removed.
    approval.decision = Decision::NotAllowed;
    if (!login || !holder::contract::read_push_permission(permission).can_push) return approval;
    account = {*account_id, *login};
  }
  approval.decision = Decision::Approve;
  const auto activity_scope = holder::core::activity().begin();
  add_key(client, repository, request, account, std::nullopt, true, record, approval);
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
