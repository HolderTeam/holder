#include "github/DeviceApproval.h"

#include <chrono>
#include <optional>

namespace holder::github {
namespace {

using Decision = holder::contract::DeviceRequestVerdictDecision;

// Whether a key that was already on the repository gives this account's device what it asked for.
bool serves(const DeployKey& key, long long account_id) {
  if (key.read_only) return false;
  const auto owners = holder::contract::read_device_key_owners({{{key.id, key.title}}});
  return !owners.front().account_id || *owners.front().account_id == account_id;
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
  const auto issue = client.issue(shown.repository, shown.issue_number);
  holder::contract::DeviceRequestCheck check;
  check.repository = shown.repository;
  check.shown_author_id = shown.author_id;
  check.shown_request = shown.request;
  check.issue = {issue.author.id, issue.open && !issue.pull_request, issue.labels, issue.body};
  check.automatic = automatic;
  if (automatic) check.edited = client.issue_edited(shown.repository, shown.issue_number);
  // By ID: a login can have passed to someone else since.
  const auto login = client.login_for(shown.author_id);
  check.permission = login ? client.permission(shown.repository, *login) : "none";

  Approval approval;
  approval.login = login.value_or("");
  approval.decision = holder::contract::check_device_request(check).decision;
  if (approval.decision != Decision::Approve) return approval;

  const auto key = holder::contract::describe_device_key(
      {shown.request, shown.repository, holder::contract::GitHostAccount{shown.author_id, *login}}
  );
  const auto added_by = client.authenticated_user().login;
  const auto added = client.add_deploy_key(shown.repository, key.title, shown.request.public_key);
  if (added.existing && !serves(*added.existing, shown.author_id)) {
    approval.status = ApprovalStatus::KeyConflict;
    return approval;
  }

  holder::contract::ProjectDevice device;
  device.deploy_key_id = added.id;
  device.key_fingerprint = key.key_fingerprint;
  device.repository = shown.repository;
  device.device_name = shown.request.device_name;
  device.host_user_id = shown.author_id;
  device.host_login = *login;
  device.request_number = shown.issue_number;
  device.added_at = now_seconds();
  device.added_by = added_by;
  try {
    record(device);
  } catch (const std::exception& error) {
    // The issue stays open, so approving again finds the key and records it.
    approval.status = ApprovalStatus::AddedNotRecorded;
    approval.error = error.what();
    return approval;
  }

  try {
    // The device's name is the requester's text, so it isn't repeated in the owner's comment.
    client.comment_and_close(
        shown.repository,
        shown.issue_number,
        "Added this device for " + *login + ". It can sync now.",
        true
    );
    approval.status = ApprovalStatus::Added;
  } catch (const GitHubError& error) {
    approval.status = ApprovalStatus::AddedNotClosed;
    approval.error = error.what();
  }
  return approval;
}

void decline_device(
    GitHubClient& client,
    const std::string& repository,
    std::int32_t issue_number
) {
  client.comment_and_close(repository, issue_number, "Not added.", false);
}

} // namespace holder::github
