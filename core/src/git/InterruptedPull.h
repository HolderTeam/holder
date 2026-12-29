#pragma once

#include <filesystem>

struct git_oid;
struct git_repository;

// A pull that brings in both devices' changes takes several steps, and only the last one has
// everything. If Holder stops in between, the next pull would find the histories already joined and
// nothing to settle, and what this device changed would be lost (#1031). So a pull is noted in the
// Git folder before it changes anything, and one that never finished is undone the next time the
// project is used: its files and branch go back to how they were, and the next pull starts again.
namespace holder::git {

// Called by GitRepo just before a pull changes the project's files, with both commits it joins:
// [local] is null for a project's first pull, before it has any.
void note_pull(
    git_repository* repo,
    const git_oid* local,
    const git_oid& remote,
    bool fast_forward
);

// The pull has everything, or changed nothing.
void forget_pull(const std::filesystem::path& root);

// Whether a pull was interrupted, or was undone and the index hasn't been rebuilt since. Not one
// that is under way in this process.
bool pull_interrupted(const std::filesystem::path& root);

// Undoes an interrupted pull, if there is one. The note stays until forget_pull, which whoever
// rebuilds the index calls. Under the project's lock. Can itself be interrupted.
// A merge that isn't settled can hold a card twice, so it's undone even if another program has
// committed since: those commits are kept as a branch.
void undo_interrupted_pull(const std::filesystem::path& root);

// A pull under way in this process, whose steps open the project like any other change.
class PullUnderWay {
 public:
  explicit PullUnderWay(const std::filesystem::path& root);
  ~PullUnderWay();
  PullUnderWay(const PullUnderWay&) = delete;
  PullUnderWay& operator=(const PullUnderWay&) = delete;

 private:
  std::filesystem::path root_;
};

} // namespace holder::git
