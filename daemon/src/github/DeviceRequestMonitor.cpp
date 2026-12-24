#include "github/DeviceRequestMonitor.h"

#include "api/support/Time.h"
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

} // namespace

std::optional<std::string> github_repository(const std::string& remote_url) {
  // Git's forms: scheme://[user@]host[:port]/path, and [user@]host:path for SSH.
  std::string_view rest = remote_url;
  std::string scheme;
  char path_after = ':';
  if (const auto end = rest.find("://"); end != std::string_view::npos) {
    scheme = lower(rest.substr(0, end));
    rest.remove_prefix(end + 3);
    path_after = '/';
  }
  const auto end = rest.find(path_after);
  if (end == std::string_view::npos) return std::nullopt;
  auto host = rest.substr(0, end);
  if (host.find('/') != std::string_view::npos)
    return std::nullopt; // a path that happens to have a colon
  rest.remove_prefix(end + 1);
  if (const auto user = host.rfind('@'); user != std::string_view::npos)
    host.remove_prefix(user + 1);
  const auto name = lower(host);
  const bool on_github = scheme.empty()    ? name == "github.com"
                         : scheme == "ssh" ? name == "github.com" || name == "github.com:22" ||
                                                 name == "ssh.github.com:443"
                                           : scheme == "https" &&
                                                 (name == "github.com" || name == "github.com:443");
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
    state_.hidden.clear();
    state_.problem.reset();
    return kCheckIntervalSeconds;
  }

  if (account_id_ != client->account_id) {
    // What another account could see and had done isn't this one's.
    account_id_ = client->account_id;
    left_open_.clear();
    std::lock_guard lock(state_mutex_);
    state_ = {};
    state_.account_id = account_id_;
  }
  const auto before = requests();
  std::vector<PendingRequest> pending;
  std::vector<HiddenRepository> hidden;
  std::optional<ErrorKind> problem;
  int wait = kCheckIntervalSeconds;
  bool stopped = false;
  const auto failed = [&](const std::string& repository, const GitHubError& error) {
    spdlog::warn("couldn't check {} for device requests: {}", repository, error.what());
    problem = error.kind;
    wait = std::max(wait, error.retry_after_seconds.value_or(0));
    stopped = stops_everything(error.kind);
  };
  for (const auto& [project_id, repository] : shared) {
    if (!stopped) {
      try {
        auto found = check_project(client->client, project_id, repository);
        std::ranges::move(found.pending, std::back_inserter(pending));
        if (found.hidden) hidden.push_back({project_id, repository});
        if (found.stopped) failed(repository, *found.stopped);
        continue;
      } catch (const GitHubError& error) {
        failed(repository, error);
      } catch (const std::exception& error) {
        failed(repository, {ErrorKind::Unexpected, error.what()});
      }
    }
    // Not checked this time, so what was waiting there still is, as far as anyone knows.
    const auto here = [&](const auto& known) {
      return known.project_id == project_id && known.repository == repository;
    };
    std::ranges::copy_if(before.pending, std::back_inserter(pending), here);
    std::ranges::copy_if(before.hidden, std::back_inserter(hidden), here);
  }

  std::lock_guard lock(state_mutex_);
  state_.pending = std::move(pending);
  state_.hidden = std::move(hidden);
  state_.problem = problem;
  if (!problem) state_.checked_at = options_.now();
  return wait;
}

DeviceRequestMonitor::ProjectCheck DeviceRequestMonitor::check_project(
    GitHubClient& client,
    const std::string& project_id,
    const std::string& repository
) {
  ProjectCheck check;
  // Only an admin can add a device, so nobody else is asked to.
  const auto access = client.repository_info(repository).access;
  check.hidden = access == RepositoryAccess::NotVisible;
  if (access != RepositoryAccess::Admin) return check;
  const bool automatic = settings_.automatic_approval(project_id, repository);
  for (const auto& issue : client.open_issues(repository, holder::message::kDeviceRequestLabel)) {
    PendingRequest request{project_id, repository, issue.number, issue.author, std::nullopt};
    request.request = holder::contract::read_device_request_text({issue.body}).request;
    if (automatic && request.request && !check.stopped && approved(client, request, check.stopped))
      continue;
    check.pending.push_back(std::move(request));
  }
  if (check.pending.empty() || check.stopped) return check;

  try {
    const auto keys = client.deploy_keys(repository);
    for (auto& request : check.pending)
      request.has_access = request.request && std::ranges::any_of(keys, [&](const DeployKey& key) {
                             return same_key(key.key, request.request->public_key);
                           });
  } catch (const GitHubError& error) {
    check.stopped = error;
  }
  return check;
}

bool DeviceRequestMonitor::approved(
    GitHubClient& client,
    PendingRequest& pending,
    std::optional<GitHubError>& stopped
) {
  const auto name = pending.repository + "#" + std::to_string(pending.issue_number);
  try {
    if (const auto left = left_open_.find(name);
        left != left_open_.end() && left->second == pending.request->public_key) {
      // Added and recorded already, so only the closing is left. If the owner has removed the key
      // since, it isn't added back: the request waits for them to approve or decline it.
      const auto keys = client.deploy_keys(pending.repository);
      pending.has_access = std::ranges::any_of(keys, [&](const DeployKey& key) {
        return !key.read_only && same_key(key.key, left->second);
      });
      if (!pending.has_access) return false;
      client.close_issue(
          pending.repository,
          pending.issue_number,
          "Added this device. It can sync now.",
          true
      );
      left_open_.erase(left);
      return true;
    }

    const auto approval = approve_device(
        client,
        {pending.repository, pending.issue_number, pending.author.id, *pending.request},
        true,
        [&](const holder::contract::ProjectDevice& device, std::optional<long long> replaced) {
          options_.record(pending.project_id, device, replaced);
        }
    );
    if (approval.status == ApprovalStatus::AddedNotRecorded) {
      spdlog::warn("added the device in {} but couldn't record it: {}", name, approval.error);
      pending.has_access = true;
      return false;
    }
    if (approval.status == ApprovalStatus::AddedNotClosed) {
      left_open_[name] = pending.request->public_key;
      pending.has_access = true;
      if (stops_everything(approval.not_closed->kind)) stopped = approval.not_closed;
    } else if (approval.status != ApprovalStatus::Added) {
      return false;
    }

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
  } catch (const GitHubError& error) {
    if (stops_everything(error.kind)) stopped = error;
    spdlog::warn("couldn't approve {}: {}", name, error.what());
  } catch (const std::exception& error) {
    spdlog::warn("couldn't approve {}: {}", name, error.what());
  }
  // One request's trouble shouldn't hide the others: this one waits for the owner.
  return false;
}

SignedInClient DeviceRequestMonitor::signed_in_client() const {
  auto client = options_.client();
  if (!client) throw GitHubError(ErrorKind::Unauthorized, "Sign in to GitHub to continue.");
  return std::move(*client);
}

void DeviceRequestMonitor::update(
    const std::string& project_id,
    std::int32_t issue_number,
    bool gone
) {
  const auto is_it = [&](const PendingRequest& request) {
    return request.project_id == project_id && request.issue_number == issue_number;
  };
  std::lock_guard lock(state_mutex_);
  if (gone) {
    std::erase_if(state_.pending, is_it);
  } else {
    for (auto& request : state_.pending)
      if (is_it(request)) request.has_access = true;
  }
}

Approval DeviceRequestMonitor::approve(const std::string& project_id, const ShownRequest& shown) {
  std::lock_guard one_check(check_mutex_);
  auto client = signed_in_client();
  auto approval = approve_device(
      client.client,
      shown,
      false,
      [&](const holder::contract::ProjectDevice& device, std::optional<long long> replaced) {
        options_.record(project_id, device, replaced);
      }
  );
  if (approval.status == ApprovalStatus::Added) {
    left_open_.erase(shown.repository + "#" + std::to_string(shown.issue_number));
    update(project_id, shown.issue_number, true);
  } else if (approval.status == ApprovalStatus::AddedNotRecorded ||
             approval.status == ApprovalStatus::AddedNotClosed) {
    update(project_id, shown.issue_number, false);
  }
  return approval;
}

Approval DeviceRequestMonitor::add_sent(
    const std::string& project_id,
    const std::string& repository,
    const holder::contract::DeviceRequest& request,
    std::optional<long long> account_id
) {
  std::lock_guard one_check(check_mutex_);
  auto client = signed_in_client();
  return add_sent_device(
      client.client,
      repository,
      request,
      account_id,
      [&](const holder::contract::ProjectDevice& device, std::optional<long long> replaced) {
        options_.record(project_id, device, replaced);
      }
  );
}

DeclineOutcome DeviceRequestMonitor::decline(
    const std::string& project_id,
    const std::string& repository,
    std::int32_t issue_number,
    const std::optional<holder::contract::DeviceRequest>& shown
) {
  std::lock_guard one_check(check_mutex_);
  auto client = signed_in_client();
  const auto outcome = decline_device(client.client, repository, issue_number, shown);
  if (outcome == DeclineOutcome::HasAccess) {
    update(project_id, issue_number, false);
  } else {
    left_open_.erase(repository + "#" + std::to_string(issue_number));
    update(project_id, issue_number, true);
  }
  return outcome;
}

DeviceRequests DeviceRequestMonitor::requests() const {
  std::lock_guard lock(state_mutex_);
  return state_;
}

} // namespace holder::github
