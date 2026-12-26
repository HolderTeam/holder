#pragma once

#include "core/SerialExecutor.h"
#include "git/GitOps.h"

namespace holder::git {

class ExecutorGitOps final : public GitOps {
 public:
  ExecutorGitOps(GitOps& inner, const holder::core::SerialExecutor& executor);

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
  PushResult push_branch_to(
      const std::string& name,
      const std::string& expected_url,
      const std::string& branch,
      bool set_upstream
  ) override;
  void pull_fetched_ff_only(const std::string& name) override;
  std::optional<std::string> fetched_remote_oid_hex(const std::string& name) override;
  RemoteProbeResult probe_remote(const std::string& name) override;
  RemoteProbeResult probe_remote_url(const std::string& url) override;
  PushResult push_branch(const std::string& name, const std::string& branch, bool set_upstream)
      override;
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
  std::optional<std::string> read_blob(const std::string& oid_hex) override;
  void keep_blob(const std::string& bytes) override;
  std::filesystem::path repo_dir() const override;

 private:
  GitOps& inner_;
  const holder::core::SerialExecutor& executor_;
};

} // namespace holder::git
