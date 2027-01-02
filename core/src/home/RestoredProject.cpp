#include "home/RestoredProject.h"

#include "git/GitRepo.h"
#include "git/InterruptedPull.h"
#include "home/MergeHome.h"
#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "sync/PullConflictResolution.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;
using nlohmann::json;

constexpr const char* kNotePath = ".git/holder-to-become-real.json";
// A copy of the real project, where the cards are laid over it.
constexpr const char* kCopyPath = ".git/holder-real-copy";

fs::path note_of(const Project& project) { return fs::path(project.root_path) / kNotePath; }

void write_note(const Project& project, const json& note) {
  const holder::core::RealFs files;
  const fs::path temporary = note_of(project).string() + ".tmp";
  files.write_file(temporary, note.dump());
  files.rename(temporary, note_of(project));
}

void remove_copy(const Project& project) {
  std::error_code error;
  fs::remove_all(fs::path(project.root_path) / kCopyPath, error);
  if (error) spdlog::warn("Can't delete the copy of a project: {}", error.message());
}

// Lays the cards over the real project, and gives the commit that has both.
std::string lay_over(
    holder::git::GitOps& git,
    holder::git::GitRepo& repo,
    const Project& project,
    const Project& real,
    long long now
) {
  remove_copy(project); // From a try that was stopped.
  auto copy = real;
  copy.root_path = (fs::path(project.root_path) / kCopyPath).string();
  repo.copy_fetched("origin", copy.root_path);
  if (holder::project::read_project_manifest(copy.root_path).project_id != project.project_id)
    throw std::runtime_error("another project is at that address");
  auto restored = project;
  restored.git_remote_url.reset(); // No other device has it.
  (void)copy_home_into(git, restored, copy, {}, now);
  holder::git::GitRepo laid;
  laid.open_existing(copy.root_path);
  return *laid.head_oid();
}

} // namespace

void become_later(const Project& project, const Project& real) {
  write_note(
      project,
      {{"version", 1},
       {"address", real.git_remote_url.value_or("")},
       {"project_key_id", real.project_key_id ? json(*real.project_key_id) : json()}}
  );
}

bool is_to_become_real(const Project& project) { return fs::exists(note_of(project)); }

void become_real(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const Project& project,
    long long now
) {
  auto note = json::parse(holder::core::RealFs().read_file(note_of(project)));
  if (note.at("address") != project.git_remote_url.value_or("")) {
    // The person has given it another address since.
    fs::remove(note_of(project));
    return;
  }
  auto real = project;
  if (note.at("project_key_id").is_string())
    real.project_key_id = note.at("project_key_id").get<std::string>();

  const holder::git::PullUnderWay under_way(project.root_path);
  holder::git::GitRepo repo;
  repo.open_existing(project.root_path);
  // Otherwise only the database is left to do.
  if (!note.contains("commit") ||
      !repo.head_contains_commit(note.at("commit").get<std::string>())) {
    holder::sync::check_is_same_project(git, project);
    check_is_saved(project);
    const auto commit = lay_over(git, repo, project, real, now);
    note["commit"] = commit;
    write_note(project, note);
    repo.replace_with(fs::path(project.root_path) / kCopyPath, commit);
  }
  holder::store::Rebuilder(db, fts).rebuild_project(real, [&] {
    holder::project::ProjectRepo projects(db);
    projects.update_project_key_id(project.project_id, real.project_key_id, now);
    const auto manifest = holder::project::read_project_manifest(project.root_path);
    projects.update_name(project.project_id, manifest.name, now);
    // Until now it would be undone. From here it is finished instead.
    holder::git::forget_pull(project.root_path);
  });
  if (project.project_key_id && real.project_key_id)
    holder::privacy::key_was_replaced(
        project.project_id,
        *project.project_key_id,
        *real.project_key_id
    );
  fs::remove(note_of(project));
  remove_copy(project);
  git.open_for_writing(project.root_path);
  spdlog::info("Restored project {} is the real one now", project.project_id);
}

} // namespace holder::home
