#pragma once

#include "platform/Fs.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::git {
class GitOps;
}
namespace holder::model {
struct Project;
}
namespace holder::platform {
class Tx;
}

namespace holder::card {

// Used under the project operation lock. The journal holds each path's original and
// intended bytes (still encrypted for encrypted projects), the index and HEAD. A caught
// failure rolls the operation back. After an interruption, recovery keeps the
// operation if its commit landed and otherwise undoes its uncommitted file writes;
// it never moves Git refs. It never resets the working tree.
class CardMutation {
 public:
  CardMutation(
      holder::core::Fs& fs,
      const std::filesystem::path& root,
      const std::vector<std::string>& paths,
      // Intended bytes for each changed path; nullopt removes it. Other paths are unchanged.
      const std::map<std::string, std::optional<std::string>>& changes
  );
  ~CardMutation();
  CardMutation(const CardMutation&) = delete;
  CardMutation& operator=(const CardMutation&) = delete;
  void begin();
  void preserve_unrelated_index();
  void rollback();
  void finish();

  // An interrupted change, or pull (git/InterruptedPull.h).
  static bool pending(const std::filesystem::path& root);
  static void recover_files(holder::core::Fs& fs, const std::filesystem::path& root);
  static void finish_recovery(holder::core::Fs& fs, const std::filesystem::path& root);

 private:
  struct State;
  std::unique_ptr<State> state_;
};

void commit_project_mutation(
    holder::core::Fs& fs,
    holder::git::GitOps& git,
    const holder::model::Project& project,
    holder::platform::Tx& tx,
    const std::vector<std::string>& paths,
    const std::vector<std::pair<std::string, std::string>>& renames,
    const std::vector<std::pair<std::string, std::string>>& writes,
    const std::string& message,
    const std::vector<std::string>& deletions = {}
);
} // namespace holder::card
