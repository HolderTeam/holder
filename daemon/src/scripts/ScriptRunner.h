#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace holder::llm {
class OwnedProcess;
}

namespace holder::scripts {

// It hasn't been allowed on this computer, or not as it is now.
struct ScriptNotAllowed : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ScriptBusy : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct ScriptUnavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Script {
  std::string project_id;
  std::string card_id;
  std::string code;
};

struct Permission {
  std::string code; // exactly what was allowed
  long long allowed_at = 0;
};

struct ScriptRun {
  std::string run_id;
  std::string project_id;
  std::string card_id;
  long long started_at = 0;
  std::optional<long long> ended_at;
  // running, finished, failed, stopped, or interrupted when Holder ended first.
  std::string status;
};

// Which scripts may run on this computer, and what they did. All of it stays here: none of it is
// in a project, and so none of it syncs.
class ScriptRunner {
 public:
  using Environment = std::vector<std::pair<std::string, std::string>>;

  struct Host {
    std::function<std::filesystem::path()> python; // empty when it isn't installed
    std::function<std::string()> new_id;
    std::function<long long()> now;
    // What the script needs to reach Holder.
    std::function<Environment(const ScriptRun&)> environment;
  };

  ScriptRunner(std::filesystem::path root, Host host);
  ~ScriptRunner();

  std::optional<Permission> permission(const Script& script) const;
  void allow(const Script& script);
  // Also stops it.
  void forbid(const Script& script);

  ScriptRun run(const Script& script);
  // What it has done stays. Nothing changes if it has ended.
  void stop(const std::string& run_id);
  std::optional<ScriptRun> find(const std::string& run_id) const;
  // The latest first.
  std::vector<ScriptRun> runs(const std::string& project_id, const std::string& card_id) const;
  // The end of what it printed.
  std::string output(const std::string& run_id) const;
  // The code it ran, which may have changed since.
  std::string code(const std::string& run_id) const;

  // Ends every run, when Holder does.
  void stop_all();

 private:
  struct Running;

  std::filesystem::path permission_file(const Script& script) const;
  std::filesystem::path run_folder(const std::string& run_id) const;
  void ended(const std::string& run_id, int exit_code);
  void forget_old(const Script& script);

  const std::filesystem::path root_;
  const Host host_;
  mutable std::mutex mutex_;
  std::map<std::string, ScriptRun> runs_;
  std::map<std::string, std::unique_ptr<Running>> running_;
  bool stopping_ = false;
};

} // namespace holder::scripts
