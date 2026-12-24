#include "github/DeviceRequestMonitor.h"

#include "api/support/Time.h"
#include "core/ActivityTracker.h"
#include "github/DeviceApproval.h"
#include "message/DeviceRequestText.h"
#include "message/HolderMessage.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <string_view>
#include <thread>
#include <utility>

namespace holder::github {
namespace {

constexpr int kCheckIntervalSeconds = 300;
constexpr std::size_t kMaxAdded = 50;

// Whether nothing else will work either until this is put right.
bool stops_everything(ErrorKind kind) {
  return kind == ErrorKind::Unauthorized || kind == ErrorKind::RateLimited ||
         kind == ErrorKind::Offline;
}

} // namespace

std::optional<std::string> github_repository(const std::string& remote_url) {
  std::string_view rest = remote_url;
  bool on_github = false;
  for (const std::string_view start :
       {"git@github.com:",
        "ssh://git@github.com/",
        "ssh://git@ssh.github.com:443/",
        "https://github.com/"}) {
    if (!rest.starts_with(start)) continue;
    rest.remove_prefix(start.size());
    on_github = true;
    break;
  }
  if (!on_github) return std::nullopt;
  if (rest.ends_with('/')) rest.remove_suffix(1);
  if (rest.ends_with(".git")) rest.remove_suffix(4);
  std::string repository(rest);
  if (!holder::message::is_repository(repository)) return std::nullopt;
  return repository;
}

DeviceRequestMonitor::DeviceRequestMonitor(
    const SharingSettings& settings,
    DeviceRequestMonitorOptions options
)
    : settings_(settings),
      options_(std::move(options)) {
  if (!options_.now) options_.now = api::support::now_epoch_seconds;
}

void DeviceRequestMonitor::run(const holder::core::SignalHandler& signals) {
  while (!signals.is_requested()) {
    int wait = kCheckIntervalSeconds;
    try {
      wait = check();
    } catch (const std::exception& error) {
      spdlog::warn("checking for device requests failed: {}", error.what());
    }
    for (int slept = 0; slept < wait && !signals.is_requested(); ++slept)
      std::this_thread::sleep_for(std::chrono::seconds(1));
  }
}

int DeviceRequestMonitor::check() {
  std::lock_guard one_check(check_mutex_);
  std::vector<std::pair<std::string, std::string>> shared; // project, repository
  for (const auto& project : options_.projects())
    if (auto repository = github_repository(project.remote_url))
      shared.emplace_back(project.project_id, std::move(*repository));

  auto client = shared.empty() ? std::nullopt : options_.client();
  if (!client) {
    std::lock_guard lock(state_mutex_);
    state_.pending.clear();
    state_.problem.reset();
    return kCheckIntervalSeconds;
  }

  // A daemon started with --idle-exit must not stop in the middle of an approval.
  const auto activity_scope = holder::core::activity().begin();
  const auto before = requests().pending;
  std::vector<PendingRequest> pending;
  std::optional<ErrorKind> problem;
  int wait = kCheckIntervalSeconds;
  bool stopped = false;
  for (const auto& [project_id, repository] : shared) {
    if (!stopped) {
      try {
        auto found = check_project(*client, project_id, repository);
        std::ranges::move(found, std::back_inserter(pending));
        continue;
      } catch (const GitHubError& error) {
        spdlog::warn("couldn't check {} for device requests: {}", repository, error.what());
        problem = error.kind;
        wait = std::max(wait, error.retry_after_seconds.value_or(0));
        stopped = stops_everything(error.kind);
      }
    }
    // Not checked this time, so what was waiting there still is, as far as anyone knows.
    std::ranges::copy_if(before, std::back_inserter(pending), [&](const PendingRequest& request) {
      return request.project_id == project_id && request.repository == repository;
    });
  }

  std::lock_guard lock(state_mutex_);
  state_.pending = std::move(pending);
  state_.problem = problem;
  if (!problem) state_.checked_at = options_.now();
  return wait;
}

std::vector<PendingRequest> DeviceRequestMonitor::check_project(
    GitHubClient& client,
    const std::string& project_id,
    const std::string& repository
) {
  // Only an admin can add a device, so nobody else is asked to.
  if (client.repository_access(repository) != RepositoryAccess::Admin) return {};
  const bool automatic = settings_.automatic_approval(project_id, repository);
  std::vector<PendingRequest> pending;
  for (const auto& issue : client.open_issues(repository, holder::message::kDeviceRequestLabel)) {
    PendingRequest request{project_id, repository, issue.number, issue.author, std::nullopt};
    request.request = holder::contract::read_device_request_text({issue.body}).request;
    if (automatic && request.request && approved(client, request)) continue;
    pending.push_back(std::move(request));
  }
  return pending;
}

bool DeviceRequestMonitor::approved(GitHubClient& client, const PendingRequest& pending) {
  const auto key = pending.repository + "#" + std::to_string(pending.issue_number);
  // Trying again would comment on the issue every few minutes.
  if (left_open_.contains(key)) return false;

  Approval approval;
  try {
    approval = approve_device(
        client,
        {pending.repository, pending.issue_number, pending.author.id, *pending.request},
        true,
        [&](const holder::contract::ProjectDevice& device) {
          options_.record(pending.project_id, device);
        }
    );
  } catch (const GitHubError& error) {
    if (stops_everything(error.kind)) throw;
    // One request's trouble shouldn't hide the others: this one waits for the owner.
    spdlog::warn("couldn't add the device in {}: {}", key, error.what());
    return false;
  }

  if (approval.status == ApprovalStatus::AddedNotRecorded)
    spdlog::warn("added the device in {} but couldn't record it: {}", key, approval.error);
  if (approval.status == ApprovalStatus::AddedNotClosed) left_open_.insert(key);
  if (approval.status != ApprovalStatus::Added && approval.status != ApprovalStatus::AddedNotClosed)
    return false;

  std::lock_guard lock(state_mutex_);
  state_.added.push_back({
      pending.project_id,
      pending.repository,
      pending.issue_number,
      approval.login,
      pending.request->device_name,
      options_.now(),
  });
  if (state_.added.size() > kMaxAdded) state_.added.erase(state_.added.begin());
  return approval.status == ApprovalStatus::Added;
}

DeviceRequests DeviceRequestMonitor::requests() const {
  std::lock_guard lock(state_mutex_);
  return state_;
}

} // namespace holder::github
