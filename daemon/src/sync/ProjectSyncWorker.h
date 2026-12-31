#pragma once

#include "git/GitCredentialProvider.h"
#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "platform/Db.h"
#include "platform/Signal.h"

#include <filesystem>
#include <functional>
#include <memory>

namespace holder::sync {

struct ProjectSyncWorkerIntervals {
  int push_interval_seconds = 1200;
  int pull_interval_seconds = 300;
  int poll_interval_seconds = 30;
  // With changes waiting to be sent, so that people sharing a project see them soon.
  int changes_push_interval_seconds = 30;
  // While somebody has Holder open.
  int open_pull_interval_seconds = 60;
};

// Whether an app is open on this daemon.
using SomebodyHere = std::function<bool()>;

// Makes the credentials for one GitOps. Without it, Git uses its default.
using MakeCredentials = std::function<std::shared_ptr<holder::git::GitCredentialProvider>()>;

// Finishes a Home that has been fetched to take in this device's own (sync/ProjectSyncOperation.h).
using FinishHome = std::function<void(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    holder::git::GitOps& git,
    const std::string& project_id
)>;

class ProjectSyncWorker {
 public:
  explicit ProjectSyncWorker(
      std::filesystem::path db_path,
      ProjectSyncWorkerIntervals intervals = {},
      MakeCredentials make_credentials = {},
      SomebodyHere somebody_here = {},
      FinishHome finish_home = {}
  );

  void run(const holder::core::SignalHandler& signals);

  // Pushes, now, every project with commits that have not been pushed. For the way out of an
  // idle exit. It ignores the push interval but still respects the back-off after a failed
  // push, so an offline machine is not held up retrying. Returns how many pushes it attempted.
  int run_final_push();

  static void set_fail_post_pull_metrics_for_tests(bool enabled);
  static void set_fail_post_push_metrics_for_tests(bool enabled);

 private:
  long long now_epoch_seconds() const;
  void run_startup_pull_pass();
  // Makes hidden cards reachable again in every project. Pulls repair what they bring in, so this
  // catches what changed while the daemon was not running: a card file removed or edited by hand,
  // or a project last opened by an older version.
  void run_startup_repair_pass();
  int run_push_cycle(bool final_push = false);
  std::function<void(const std::string&)> finish_home(
      holder::platform::Db& db,
      holder::index::FtsIndexer& fts,
      holder::git::GitOps& git
  ) const;

  std::filesystem::path db_path_;
  MakeCredentials make_credentials_;
  int push_interval_seconds_ = 1200;
  int pull_interval_seconds_ = 300;
  int poll_interval_seconds_ = 30;
  int changes_push_interval_seconds_ = 30;
  int open_pull_interval_seconds_ = 60;
  SomebodyHere somebody_here_;
  FinishHome finish_home_;
};

} // namespace holder::sync
