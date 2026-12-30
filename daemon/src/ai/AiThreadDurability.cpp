#include "ai/AiThreadDurability.h"

#include "ai/AiMessagePaths.h"
#include "ai/AiMessageRepo.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "ai/AiThreadStateDurability.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "platform/Fs.h"
#include "platform/ProjectFileRemoval.h"
#include "platform/Tx.h"
#include "project/ProjectRepo.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace holder::ai {
namespace {

holder::model::Project require_project(holder::platform::Db& db, const std::string& project_id) {
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project.has_value()) throw std::runtime_error("project not found for AI thread");
  return *project;
}

std::filesystem::path thread_manifest_relative_path(const std::string& thread_id) {
  const std::string_view id(thread_id);
  // IDs supply the filename and both shard names. Keep them portable across
  // filesystems, including Windows' separator and trailing-dot rules.
  if (id.size() < 4 || id.find_first_of("/\\:<>|\"?*") != id.npos ||
      std::ranges::any_of(
          id,
          [](unsigned char ch) {
            return ch < 32;
          }
      ) ||
      id[1] == '.' || id[1] == ' ' || id[3] == '.' || id[3] == ' ')
    throw std::invalid_argument("Invalid AI thread ID for a project file.");

  return std::filesystem::path(ai_thread_manifest_rel_path(thread_id));
}

} // namespace

std::filesystem::path checked_ai_thread_manifest_path(
    const std::filesystem::path& root,
    const std::string& thread_id
) {
  const auto relative = thread_manifest_relative_path(thread_id);
  holder::core::require_no_link_below(root, relative);
  // The root itself may be an alias chosen by the owner. Resolve it before
  // comparing so aliases beneath it, including junctions, are refused.
  const auto resolved_root = std::filesystem::weakly_canonical(root);
  const auto require_directory_or_missing = [](const std::filesystem::path& path) {
    const auto status = std::filesystem::symlink_status(path);
    if (status.type() != std::filesystem::file_type::not_found &&
        !std::filesystem::is_directory(status))
      throw std::runtime_error("AI thread manifest parent is not a directory.");
  };
  auto parent = resolved_root;
  require_directory_or_missing(parent);
  for (const auto& component : relative.parent_path()) {
    parent /= component;
    require_directory_or_missing(parent);
  }
  if (std::filesystem::weakly_canonical(resolved_root / relative) != resolved_root / relative)
    throw std::runtime_error("AI thread manifest path resolves through a link inside the project.");
  const auto status = std::filesystem::symlink_status(resolved_root / relative);
  if (status.type() != std::filesystem::file_type::not_found &&
      !std::filesystem::is_regular_file(status))
    throw std::runtime_error("AI thread manifest is not a regular file.");
  return relative;
}

void write_ai_metadata(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::function<void()>& change
) {
  const auto project = require_project(db, project_id);
  const auto mutex = holder::git::repo_mutex_for(project.root_path);
  const std::lock_guard lock(*mutex);
  // Check Git before touching SQLite. If the subsequent file write itself
  // encounters a lock, roll back the rows so a refused change isn't listed.
  holder::git::GitRepo git;
  git.open_for_writing(project.root_path);
  holder::platform::Tx tx(db);
  change();
  tx.commit();
}

void create_ai_thread(holder::platform::Db& db, const holder::model::AiThread& thread) {
  write_ai_metadata(db, thread.project_id, [&] {
    AiThreadRepo(db).create(thread);
    persist_ai_thread(db, thread, "Add AI thread metadata");
  });
}

void persist_ai_thread(
    holder::platform::Db& db,
    const holder::model::AiThread& thread,
    const std::string& commit_message
) {
  const auto project = require_project(db, thread.project_id);
  holder::git::RealGitOps git;
  auto operation = git.lock_operation(project.root_path);
  holder::ai::write_ai_thread_manifest(git, project, thread);
  git.commit(commit_message);
}

void remove_ai_thread_files(holder::platform::Db& db, const holder::model::AiThread& thread) {
  const auto project = require_project(db, thread.project_id);
  const auto root = std::filesystem::weakly_canonical(project.root_path);
  const auto mutex = holder::git::repo_mutex_for(root);
  const std::lock_guard lock(*mutex);
  std::vector<std::filesystem::path> paths;
  for (const auto& message : AiMessageRepo(db, nullptr).list_by_thread(thread.thread_id)) {
    paths.emplace_back(holder::core::ai_message_rel_path(message.message_id));
    paths.emplace_back(holder::core::ai_message_trash_rel_path(message.message_id));
  }
  paths.push_back(thread_compaction_state_rel_path(thread.thread_id));
  // The manifest goes last, so that a deletion which stops partway leaves the thread to try again.
  paths.push_back(thread_manifest_relative_path(thread.thread_id));

  // Check every file before removing any. One at a time, as each holds its folders open.
  std::vector<std::filesystem::path> found;
  for (const auto& path : paths) {
    if (holder::platform::ProjectFileRemoval(root, path).found()) found.push_back(path);
  }
  if (found.empty() && !std::filesystem::exists(root / ".git")) return;
  holder::git::GitRepo git;
  git.open_existing_without_config_changes(root);
  const auto workdir = git.working_directory();
  if (!workdir) throw std::runtime_error("AI thread deletion requires a Git working directory.");
  // Otherwise the files would go without a commit, which stops the project syncing.
  git.require_unlocked();
  for (const auto& path : found) {
    holder::platform::ProjectFileRemoval removal(root, path);
    if (!removal.found()) continue;
    removal.require_root(*workdir);
    removal.remove();
  }
  // Include files that an earlier attempt removed without committing, even if none are left now.
  git.remove_paths(paths);
  git.commit("Remove AI thread");
}

std::size_t backfill_ai_thread_manifests(holder::platform::Db& db) {
  holder::project::ProjectRepo projects(db);
  holder::ai::AiThreadRepo threads(db);
  std::size_t written = 0;
  for (const auto& project : projects.list()) {
    // The rest can wait for the next start: one bad project must not stop the daemon.
    try {
      holder::git::RealGitOps git;
      auto operation = git.lock_operation(project.root_path);
      std::size_t changed = 0;
      for (const auto& thread : threads.list(project.project_id)) {
        const auto rel_path = holder::ai::ai_thread_manifest_rel_path(thread.thread_id);
        if (std::filesystem::is_regular_file(std::filesystem::path(project.root_path) / rel_path)) {
          continue;
        }
        holder::ai::write_ai_thread_manifest(git, project, thread);
        ++changed;
      }
      if (changed > 0) git.commit("Add durable AI thread metadata");
      written += changed;
    } catch (const std::exception& error) {
      spdlog::warn(
          "Skipping AI thread metadata for project {}: {}",
          project.project_id,
          error.what()
      );
    }
  }
  return written;
}

} // namespace holder::ai
