#include "project/ProjectSettings.h"

#include "privacy/ProjectPrivacy.h"
#include "project/ManifestBody.h"
#include "project/ProjectManifest.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <exception>
#include <filesystem>

namespace holder::project {
namespace {

constexpr const char* kCardTitlesField = "card_titles_in_git_history";

} // namespace

ProjectSettings read_project_settings(const holder::model::Project& project) {
  const auto manifest = read_manifest_body(project);
  const auto found = manifest.find(kCardTitlesField);
  return {found != manifest.end() && found->is_boolean() && found->get<bool>()};
}

bool write_project_settings(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const ProjectSettings& settings
) {
  auto operation = git.lock_operation(project.root_path);
  auto manifest = read_manifest_body(project);
  if (read_project_settings(project) == settings) return false;
  // Off is the same as never chosen, but it is written: a device that turned it on at the same
  // time then has something to differ from.
  manifest[kCardTitlesField] = settings.card_titles_in_git_history;
  git.open_for_writing(project.root_path);
  write_manifest_body(git, project, manifest);
  if (project.privacy_mode == "encrypted_git")
    holder::privacy::assert_encryption_index_paths_safe(project.root_path, {kProjectManifestPath});
  git.commit("Update project metadata");
  return true;
}

std::string name_in_git_history(
    const holder::model::Project& project,
    const std::string& name,
    const std::string& id
) {
  if (project.privacy_mode != "encrypted_git") return name;
  try {
    return read_project_settings(project).card_titles_in_git_history ? name : id;
  } catch (const std::exception& error) {
    spdlog::warn(
        "Leaving names out of Git's history, as project settings can't be read: {}",
        error.what()
    );
    return id;
  }
}

} // namespace holder::project
