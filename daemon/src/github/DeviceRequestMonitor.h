// Finds devices asking to be added to the repositories the signed-in account can manage, while the
// daemon runs and whether or not an app is open. Where the owner turned automatic approval on, it
// adds them; otherwise they wait for the owner. It also removes the devices Holder added for people
// who can't push any more, such as someone the owner removed on GitHub's own site.
#pragma once

#include "api/Contract.h"
#include "github/Contributors.h"
#include "github/DeviceApproval.h"
#include "github/GitHubClient.h"
#include "github/SharingSettings.h"
#include "platform/Signal.h"

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::github {

// owner/repo from a remote on github.com, or nothing for any other host.
std::optional<std::string> github_repository(const std::string& remote_url);

struct SharedProject {
  std::string project_id;
  std::string remote_url;
};

struct PendingRequest {
  std::string project_id;
  std::string repository;
  std::int32_t issue_number = 0;
  Account author;
  // Nothing when the issue doesn't hold one complete request: it can only be declined.
  std::optional<holder::contract::DeviceRequest> request;
  // Its key is already on the repository, so it can sync: an approval that wasn't finished, or a
  // key added by hand. Approving finishes it; it can't be declined until the key is removed.
  bool has_access = false;
};

struct AddedDevice {
  std::string project_id;
  std::string repository;
  std::int32_t issue_number = 0;
  std::string login;
  std::optional<std::string> device_name;
  long long added_at = 0;
};

struct RemovedDevice {
  std::string project_id;
  std::string repository;
  long long deploy_key_id = 0;
  std::optional<std::string> login; // whose it was
  std::optional<std::string> device_name;
  long long removed_at = 0;
};

// A repository GitHub doesn't show the account. If it's theirs, Holder's GitHub App isn't
// installed on it; otherwise it may only be that they can't see it, or that it's gone.
struct HiddenRepository {
  std::string project_id;
  std::string repository;
};

struct DeviceRequests {
  std::optional<long long> account_id; // whose these are
  std::vector<PendingRequest> pending;
  std::vector<AddedDevice> added; // automatically, since the daemon started; the latest last
  std::vector<RemovedDevice> removed; // the same
  std::vector<HiddenRepository> hidden; // whose requests can't be found
  std::optional<long long> checked_at; // when every repository was last checked
  std::optional<ErrorKind> problem; // why the latest check couldn't finish
};

struct DeviceRequestMonitorOptions {
  // Nothing when there's no usable sign-in.
  std::function<std::optional<SignedInClient>()> client;
  std::function<std::vector<SharedProject>()> projects;
  // As RecordDevice, for a project.
  std::function<void(
      const std::string& project_id,
      const holder::contract::ProjectDevice&,
      std::optional<long long> replaced_key_id
  )>
      record;
  // A project's records of its devices.
  std::function<DeviceRecords(const std::string& project_id)> records;
  std::function<long long()> now = {}; // seconds since the Unix epoch; the system clock by default
};

class DeviceRequestMonitor {
 public:
  DeviceRequestMonitor(const SharingSettings& settings, DeviceRequestMonitorOptions options);

  // Checks now and then until the daemon stops.
  void run(const holder::core::SignalHandler& signals);
  // Checks every project once. Returns how long to leave before the next check, in seconds.
  int check();
  DeviceRequests requests() const;

  // As approve_device and decline_device, for the owner, on one of [project_id]'s requests. A check
  // running now finishes first, so the two never work on the same request. Throws GitHubError.
  Approval approve(const std::string& project_id, const ShownRequest& shown);
  // As add_sent_device.
  Approval add_sent(
      const std::string& project_id,
      const std::string& repository,
      const holder::contract::DeviceRequest& request,
      std::optional<long long> account_id
  );
  DeclineOutcome decline(
      const std::string& project_id,
      const std::string& repository,
      std::int32_t issue_number,
      const std::optional<holder::contract::DeviceRequest>& shown
  );

 private:
  struct ProjectCheck {
    std::vector<PendingRequest> pending;
    bool hidden = false;
    bool manages = false; // whether the account can remove devices
    std::optional<GitHubError> stopped; // what ended the check early, for every project
  };

  SignedInClient signed_in_client() const;
  // Changes what is known of a request before the next check: gone, or able to sync.
  void update(const std::string& project_id, std::int32_t issue_number, bool gone);
  ProjectCheck check_project(
      GitHubClient& client,
      const std::string& project_id,
      const std::string& repository
  );
  // Removes devices whose people can't push, once two checks some minutes apart agree: one odd
  // answer from GitHub shouldn't cut anybody off.
  void remove_lost_devices(
      GitHubClient& client,
      const std::string& project_id,
      const std::string& repository
  );
  // Whether the request needs nothing more from the owner. [stopped] is set when nothing else
  // will work either for now.
  bool approved(GitHubClient& client, PendingRequest& pending, std::optional<GitHubError>& stopped);

  const SharingSettings& settings_;
  DeviceRequestMonitorOptions options_;
  std::mutex check_mutex_; // one check at a time
  std::optional<long long> account_id_; // whose requests these are
  // Requests approved whose issues couldn't be closed, with the key that was added.
  std::map<std::string, std::string> left_open_;
  // When to look for lost devices next, by repository, and when each, by its key, was first seen.
  std::map<std::string, long long> next_lost_check_;
  std::map<std::pair<std::string, long long>, long long> lost_since_;
  mutable std::mutex state_mutex_;
  DeviceRequests state_;
};

} // namespace holder::github
