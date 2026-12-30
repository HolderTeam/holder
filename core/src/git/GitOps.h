#pragma once

#include "git/GitCredentialProvider.h"
#include "git/GitRepo.h"
#include "git/PushResult.h"
#include "git/RemoteProbe.h"
#include "git/RepoLocks.h"

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::git {

class GitOps {
 public:
  virtual ~GitOps() = default; // LCOV_EXCL_LINE

  // The returned non-movable guard is deliberately lexical: it must be
  // destroyed by the same thread that acquired it. Recursive locking supports
  // same-thread nesting by store operations and their helper operations.
  [[nodiscard]] GitOperationGuard lock_operation(const std::filesystem::path& repo_dir) {
    return GitOperationGuard(operation_mutex_, repo_dir);
  }

  // This adapter's own lock without the project's: for work that only this adapter's state
  // must not interleave with, such as a sync's network calls, while other contexts keep
  // writing the project.
  [[nodiscard]] std::unique_lock<std::recursive_mutex> lock_adapter() {
    return std::unique_lock<std::recursive_mutex>(operation_mutex_);
  }

  // Default no-op: implementations that don't override this keep whatever
  // default credential behavior their underlying GitRepo already has (see
  // GitRepo::set_credential_provider). Test doubles are not required to
  // override it.
  virtual void set_credential_provider(std::shared_ptr<GitCredentialProvider> /*provider*/) {}

  virtual void open_or_init(const std::filesystem::path& repo_dir) = 0;
  // open_or_init for a change (GitRepo::open_for_writing). A wrapper around another adapter must
  // forward it, or a locked project is noticed only once the change's files are written.
  virtual void open_for_writing(const std::filesystem::path& repo_dir) { open_or_init(repo_dir); }
  virtual void write_file(
      const std::filesystem::path& relative_path,
      const std::string& content
  ) = 0;
  virtual void stage_path(const std::filesystem::path& relative_path) = 0;
  // Default: repeated stage_path calls. RealGitOps overrides this to add every path to a
  // single open index and write it once, instead of reopening/rewriting the whole index file
  // per path -- see GitRepo::stage_paths. Callers staging more than a handful of paths at once
  // (CardStore::create_batch's tens-of-thousands-of-cards snapshot restore) should call this,
  // not loop stage_path, or they pay stage_path's per-call index rewrite anyway.
  virtual void stage_paths(const std::vector<std::filesystem::path>& relative_paths) {
    for (const auto& path : relative_paths) {
      stage_path(path);
    }
  }
  virtual void remove_path(const std::filesystem::path& relative_path) = 0;
  // As stage_paths: one index write for every path, where the default makes one for each.
  virtual void remove_paths(const std::vector<std::filesystem::path>& relative_paths) {
    for (const auto& path : relative_paths) {
      remove_path(path);
    }
  }
  // A caller already holding the project lock can supply a content-free
  // message for one save and receive the actual commit ID. Reading HEAD
  // afterwards could pick up a different program's commit.
  class CommitRecord {
   public:
    CommitRecord(GitOps& git, const std::string& label)
        : git_(git),
          lock_(git.lock_adapter()),
          message(label) {
      if (git_.record_) throw std::logic_error("Already recording a Git save.");
      git_.record_ = this;
    }
    ~CommitRecord() { git_.record_ = nullptr; }
    CommitRecord(const CommitRecord&) = delete;
    CommitRecord& operator=(const CommitRecord&) = delete;

   private:
    GitOps& git_;
    std::unique_lock<std::recursive_mutex> lock_;

   public:
    const std::string message;
    std::string oid;
  };

  virtual void commit(const std::string& message) = 0;
  virtual void set_remote(const std::string& name, const std::string& url) = 0;
  virtual void remove_remote(const std::string& name) = 0;
  virtual void pull_remote_ff_only(const std::string& name) = 0;
  // A pull in two halves, so a sync can fetch without the project's lock (see
  // GitRepo::fetch_remote). The defaults do nothing on fetch and the whole pull afterwards,
  // which is correct for any adapter, only without the shorter lock.
  virtual void fetch_remote(const std::string& /*name*/) {}
  virtual void pull_fetched_ff_only(const std::string& name) { pull_remote_ff_only(name); }
  // fetch_remote and push_branch, bound to the address the caller checked, as
  // effective_remote_url gave it (GitRepo throws RemoteChangedError when the remote now goes
  // elsewhere). The defaults can't check, so they transfer to whatever the remote names: a
  // wrapper around another adapter must forward these, or it drops the protection.
  virtual std::optional<std::string> effective_remote_url(const std::string& /*name*/) {
    return std::nullopt;
  }
  virtual void fetch_remote_from(const std::string& name, const std::string& /*expected_url*/) {
    fetch_remote(name);
  }
  // GitRepo::fetched_remote_oid_hex. Nothing when the adapter can't tell, as the defaults
  // above fetch nothing.
  virtual std::optional<std::string> fetched_remote_oid_hex(const std::string&) {
    return std::nullopt;
  }
  virtual RemoteProbeResult probe_remote(const std::string& name) = 0;
  // Probe an explicit URL without opening or changing a repository. Implementations
  // must reuse their configured credential provider. No fetch or ref updates occur.
  virtual RemoteProbeResult probe_remote_url(const std::string&) {
    return {
        RemoteProbeStatus::UnknownError,
        false,
        "URL probes are not supported by this Git adapter."
    };
  }
  virtual PushResult push_branch(
      const std::string& name,
      const std::string& branch,
      bool set_upstream
  ) = 0;
  virtual PushResult push_branch_to(
      const std::string& name,
      const std::string& /*expected_url*/,
      const std::string& branch,
      bool set_upstream
  ) {
    return push_branch(name, branch, set_upstream);
  }
  // These operations are needed only when a pull reports divergence. Defaults keep
  // lightweight adapters source-compatible while making pull orchestration reusable
  // outside the C API's concrete RealGitOps path.
  virtual GitRepo::DivergedMergeResult merge_remote_taking_theirs_for_conflicts( // LCOV_EXCL_START - explicit unsupported adapter defaults.
      const std::string&,
      const std::string&,
      const std::string&
  ) {
    throw std::runtime_error("Diverged pull resolution is not supported by this Git adapter.");
  } // LCOV_EXCL_STOP
  // GitRepo::merge_unrelated_remote_taking_theirs, for a recovered project's first pull.
  virtual GitRepo::DivergedMergeResult merge_unrelated_remote_taking_theirs( // LCOV_EXCL_START
      const std::string&,
      const std::string&,
      const std::string&
  ) {
    throw std::runtime_error("Diverged pull resolution is not supported by this Git adapter.");
  } // LCOV_EXCL_STOP
  virtual std::optional<std::string> read_blob_at( // LCOV_EXCL_START
      const std::string&,
      const std::filesystem::path&
  ) {
    throw std::runtime_error("Historical blob reads are not supported by this Git adapter.");
  } // LCOV_EXCL_STOP
  virtual std::optional<std::string> read_blob(const std::string&) { // LCOV_EXCL_START
    throw std::runtime_error("Blob reads are not supported by this Git adapter.");
  } // LCOV_EXCL_STOP
  // GitRepo::keep_blob. An adapter that keeps none only makes older revisions unreadable.
  virtual void keep_blob(const std::string&) {}
  virtual std::filesystem::path repo_dir() const = 0;

 protected:
  CommitRecord* recording() const { return record_; }

 private:
  CommitRecord* record_ = nullptr;
  std::recursive_mutex operation_mutex_;
};

class RealGitOps final : public GitOps {
 public:
  void set_credential_provider(std::shared_ptr<GitCredentialProvider> provider) override;
  void set_remote_git(std::shared_ptr<RemoteGit> remote_git) {
    repo_.set_remote_git(std::move(remote_git));
  }
  void open_or_init(const std::filesystem::path& repo_dir) override;
  void open_for_writing(const std::filesystem::path& repo_dir) override;
  void write_file(const std::filesystem::path& relative_path, const std::string& content) override;
  void stage_path(const std::filesystem::path& relative_path) override;
  void stage_paths(const std::vector<std::filesystem::path>& relative_paths) override;
  void remove_path(const std::filesystem::path& relative_path) override;
  void remove_paths(const std::vector<std::filesystem::path>& relative_paths) override;
  void commit(const std::string& message) override;
  void set_remote(const std::string& name, const std::string& url) override;
  void remove_remote(const std::string& name) override;
  void pull_remote_ff_only(const std::string& name) override;
  void fetch_remote(const std::string& name) override;
  void fetch_remote_from(const std::string& name, const std::string& expected_url) override;
  std::optional<std::string> effective_remote_url(const std::string& name) override;
  void pull_fetched_ff_only(const std::string& name) override;
  std::optional<std::string> fetched_remote_oid_hex(const std::string& name) override;
  RemoteProbeResult probe_remote(const std::string& name) override;
  RemoteProbeResult probe_remote_url(const std::string& url) override;
  PushResult push_branch(const std::string& name, const std::string& branch, bool set_upstream)
      override;
  PushResult push_branch_to(
      const std::string& name,
      const std::string& expected_url,
      const std::string& branch,
      bool set_upstream
  ) override;
  std::filesystem::path repo_dir() const override;

  GitRepo::DivergedMergeResult merge_remote_taking_theirs_for_conflicts(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  ) override;
  GitRepo::DivergedMergeResult merge_unrelated_remote_taking_theirs(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  ) override;
  std::optional<std::string> read_blob_at(
      const std::string& commit_oid_hex,
      const std::filesystem::path& relative_path
  ) override;
  std::optional<std::string> read_blob(const std::string& oid_hex) override {
    return repo_.read_blob(oid_hex);
  }
  void keep_blob(const std::string& bytes) override { repo_.keep_blob(bytes); }

 private:
  GitRepo repo_;
};

} // namespace holder::git
