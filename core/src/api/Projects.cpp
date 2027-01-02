// The contract's project operations (contract/interface/projects.py). The generated glue checks
// their arguments first; these do the work.
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "api/RecoverySnapshots.h"

#include "capi/Context.h"
#include "card/CardRepo.h"
#include "git/GitOps.h"
#include "history/FirstPush.h"
#include "home/FollowHome.h"
#include "home/Home.h"
#include "home/MergeHome.h"
#include "home/ProjectList.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectImport.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSettings.h"
#include "project/ProjectStore.h"
#include "project/ProjectSyncRepo.h"
#include "resource/LocationBindingStore.h"
#include "resource/LocationRepo.h"
#include "sync/ProjectSyncOperation.h"
#include "sync/UnreadProject.h"
#include "text/Ascii.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

ProjectPrivacyMode privacy_mode(const std::string& name) {
  if (name == "encrypted_git") return ProjectPrivacyMode::EncryptedGit;
  if (name == "plain") return ProjectPrivacyMode::Plain;
  throw Error("a project has an unknown privacy mode: " + name);
}

Project to_project(const holder::model::Project& project) {
  return {
      project.project_id,
      project.name,
      project.root_path,
      project.git_remote_url,
      project.git_provider,
      privacy_mode(project.privacy_mode),
      project.project_key_id,
      project.created_at,
      project.updated_at,
      holder::home::is_home(project),
      !holder::home::is_any_home(project)
  };
}

holder::model::Project find(holder_context& context, const std::string& project_id) {
  auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("project not found: " + project_id);
  return std::move(*project);
}

std::string lowered(std::string_view text) {
  std::string out;
  for (const char c : text)
    out.push_back(static_cast<char>(holder::text::ascii::to_lower(static_cast<unsigned char>(c))));
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.

bool is_called_home(const std::string& name) { return lowered(name) == lowered(HOME_PROJECT_NAME); }

std::vector<ProjectListItem> list(
    holder_context& context,
    const std::optional<std::string>& name,
    std::optional<long long> updated_after,
    std::optional<long long> updated_before,
    std::optional<ListProjectsOrder> order,
    std::int32_t limit,
    std::int32_t offset,
    bool include_card_counts
) {
  auto projects = holder::project::ProjectRepo(context.db).list();
  std::erase_if(projects, [&](const holder::model::Project& project) {
    return (name && project.name.find(*name) == std::string::npos) ||
           (updated_after && project.updated_at < *updated_after) ||
           (updated_before && project.updated_at > *updated_before);
  });
  using Order = ListProjectsOrder;
  const auto by = order.value_or(Order::UpdatedAtDesc);
  std::ranges::stable_sort(projects, [by](const auto& a, const auto& b) {
    switch (by) {
    case Order::UpdatedAtAsc:
      return a.updated_at < b.updated_at;
    case Order::CreatedAtDesc:
      return a.created_at > b.created_at;
    case Order::CreatedAtAsc:
      return a.created_at < b.created_at;
    case Order::NameDesc:
      return a.name > b.name;
    case Order::NameAsc:
      return a.name < b.name;
    case Order::UpdatedAtDesc:
      break;
    }
    return a.updated_at > b.updated_at;
  });
  // Without an order, Home comes first.
  // A device that has none, as its "Home" may be shared, still puts that one first.
  if (!order &&
      std::ranges::stable_partition(projects, holder::home::is_home).size() == projects.size())
    std::ranges::stable_partition(projects, [](const auto& project) {
      return is_called_home(project.name);
    });

  holder::card::CardRepo cards(context.db);
  std::vector<ProjectListItem> out;
  const auto start = std::min(projects.size(), static_cast<std::size_t>(offset));
  const auto end = std::min(projects.size(), start + static_cast<std::size_t>(limit));
  for (auto i = start; i < end; ++i) {
    ProjectListItem item{to_project(projects[i]), std::nullopt, std::nullopt};
    if (include_card_counts) {
      item.card_count = cards.count_listed(projects[i].project_id);
      item.root_card_count = cards.count_listed_roots(projects[i].project_id);
    }
    out.push_back(std::move(item));
  }
  return out;
}

const char* privacy_name(NewProjectPrivacyMode mode) {
  return mode == NewProjectPrivacyMode::Plain ? "plain" : "encrypted_git";
}

Project create(holder_context& context, const NewProject& request, bool from_backup) {
  // A relative directory would be read against wherever the host happens to run.
  if (request.root_path && !path_from_utf8(*request.root_path).is_absolute())
    throw InvalidArgument("root_path must be an absolute path");
  holder::model::Project project;
  project.project_id = request.project_id.value_or("");
  project.name = request.name;
  project.root_path = request.root_path.value_or("");
  project.git_remote_url = request.git_remote_url;
  project.git_provider = request.git_provider;
  project.privacy_mode = privacy_name(request.privacy_mode);
  if (request.id_scheme == NewProjectIdScheme::Uuid4) {
    project.id_scheme = holder::model::IdScheme::Uuid4;
  }
  project.created_at = request.created_at.value_or(now_epoch_seconds());
  project.updated_at = request.updated_at.value_or(project.created_at);
  if (!project.project_id.empty() &&
      holder::project::ProjectRepo(context.db).get(project.project_id))
    throw Conflict("project ID already in use: " + project.project_id);
  auto author = project.project_id.empty()
                    ? std::nullopt
                    : holder::home::author_for_restore(context.db, project.project_id);
  if (from_backup && !author) author = "";
  const bool own_root = !project.root_path.empty();
  auto created =
      holder::project::ProjectStore(context.db, context.git)
          .create(std::move(project), holder::identity::uuid_v4, context.projects_root, author);
  if (!context.registry_path.empty()) {
    holder::core::ProjectRegistry(context.registry_path).restore(created);
  } else if (own_root && !context.data_dir.empty()) {
    // Without a registry, a rebuild from the managed projects alone would lose this one.
    std::error_code ignored;
    std::filesystem::remove(holder::capi::rebuild_readiness_path(context.data_dir), ignored);
  }
  holder::capi::settle_project_list(context);
  return to_project(created);
}

Project update(
    holder_context& context,
    const std::string& project_id,
    const ProjectUpdate& request
) {
  auto project = find(context, project_id);
  // Its name isn't known until it has been read.
  holder::sync::read_unread_project(context.db, &context.fts, project);
  std::optional<holder::git::RealGitOps> own_git;
  auto& git = context.git != nullptr ? *context.git : own_git.emplace();
  auto operation = git.lock_operation(path_from_utf8(project.root_path));
  // Read again under the repository's lock.
  project = find(context, project_id);
  const auto name = request.name.value_or(project.name);
  const auto remote = request.git_remote_url.value_or(project.git_remote_url);
  const auto provider = request.git_provider.value_or(project.git_provider);
  if (name == project.name && remote == project.git_remote_url && provider == project.git_provider)
    return to_project(project);
  // One that has another name already can be called Home again.
  if (name != project.name && name != HOME_PROJECT_NAME && holder::home::is_any_home(project))
    throw Conflict("Home can't be renamed.");

  holder::project::ProjectRepo repo(context.db);
  const auto now = now_epoch_seconds();
  git.open_for_writing(path_from_utf8(project.root_path));
  if (remote != project.git_remote_url) {
    // Removing it removes what shows that this project was ever pushed.
    if (project.privacy_mode == "encrypted_git")
      holder::history::may_be_shared(path_from_utf8(project.root_path));
    // The remote is stored only once Git has it.
    if (remote) {
      try {
        git.set_remote("origin", *remote);
      } catch (const holder::model::GitLockedError&) {
        throw;
      } catch (const std::runtime_error& error) {
        throw InvalidArgument(std::string("Git does not accept the remote: ") + error.what());
      }
    } else {
      git.remove_remote("origin");
    }
    repo.update_git_remote(project_id, remote, now);
    // The old remote's history would otherwise read as this one's: "up to date" before it was
    // ever reached, or its error, or its back-off delaying the first sync.
    holder::project::ProjectSyncRepo(context.db).forget_remote(project_id, now);
  }
  if (name != project.name) repo.update_name(project_id, name, now);
  if (provider != project.git_provider) repo.update_git_provider(project_id, provider, now);
  const auto updated = find(context, project_id);
  // A recovered project commits nothing before its first pull succeeds: a commit here would
  // start a history unrelated to the remote's. That pull reads the remote's manifest, or writes
  // one from this updated row.
  if (!std::filesystem::exists(
          path_from_utf8(updated.root_path) / holder::project::kPendingRecoveryPath
      )) {
    holder::project::write_project_manifest(git, updated);
    git.commit("Update project metadata");
  } else {
    holder::project::mark_import_waiting(updated);
  }
  if (!context.registry_path.empty())
    holder::core::ProjectRegistry(context.registry_path).remember(repo.list());
  return to_project(updated);
}

// The settings come with the project's first pull. Until then there is nothing to read, and a
// commit would start a history unrelated to the remote's.
void require_synced_once(const holder::model::Project& project) {
  if (std::filesystem::exists(
          path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath
      ))
    throw Conflict("this project hasn't had its first sync yet: " + project.name);
}

ProjectSettings to_settings(const holder::project::ProjectSettings& settings) {
  return {settings.card_titles_in_git_history};
}

ProjectSettings settings(holder_context& context, const std::string& project_id) {
  const auto project = find(context, project_id);
  require_synced_once(project);
  return to_settings(holder::project::read_project_settings(project));
}

ProjectSettings change_settings(
    holder_context& context,
    const std::string& project_id,
    const ProjectSettingsUpdate& request
) {
  auto project = find(context, project_id);
  std::optional<holder::git::RealGitOps> own_git;
  auto& git = context.git != nullptr ? *context.git : own_git.emplace();
  auto operation = git.lock_operation(path_from_utf8(project.root_path));
  // Read again under the repository's lock.
  project = find(context, project_id);
  require_synced_once(project);
  auto changed = holder::project::read_project_settings(project);
  if (request.card_titles_in_git_history)
    changed.card_titles_in_git_history = *request.card_titles_in_git_history;
  holder::project::write_project_settings(git, project, changed);
  return to_settings(changed);
}

Project forget_project(holder_context& context, const holder::model::Project& project);

Project remove(holder_context& context, const std::string& project_id) {
  const auto project = find(context, project_id);
  // A Home that another device made can be: one that was opened here and isn't wanted after all.
  // Unless the person's other devices are on their way to it. Telling needs Home's key, which no
  // other project may depend on.
  const auto check_is_not_home = [&] {
    if (holder::home::is_home(project))
      throw Conflict("Home can't be deleted. It holds what's needed to open your other projects.");
  };
  const auto check_is_not_next_home = [&] {
    if (holder::home::is_moving_to(context.db, project_id))
      throw Conflict("this device's Home is already moving into that one");
  };
  // First, so that a refusal isn't noted as a removal.
  check_is_not_home();
  if (holder::home::looks_like_home(project)) check_is_not_next_home();
  const auto list_lock = holder::home::project_is_removed(context.db, project_id);
  // Again: it may have become Home while this waited for the lock, which use_home holds.
  check_is_not_home();
  const auto own = holder::home::own_home_folder(context.db);
  if (!own || !holder::home::looks_like_home(project)) return forget_project(context, project);
  std::optional<holder::git::RealGitOps> own_git;
  auto& git = context.git != nullptr ? *context.git : own_git.emplace();
  const auto home_lock = git.lock_operation(*own);
  check_is_not_next_home();
  return forget_project(context, project);
}

Project forget_project(holder_context& context, const holder::model::Project& project) {
  const auto& project_id = project.project_id;
  if (project.project_key_id && holder::home::key_came_along(project))
    holder::privacy::remove_project_key(project_id, *project.project_key_id);
  holder::platform::Tx transaction(context.db);
  holder::project::ProjectRepo(context.db).remove(project_id);
  holder::project::ProjectSyncRepo(context.db).remove(project_id);
  // The removal is remembered, so that looking for projects does not bring it back.
  std::optional<holder::core::ProjectRegistry> registry;
  if (!context.registry_path.empty()) registry.emplace(context.registry_path).forget(project);
  try {
    transaction.commit();
  } catch (...) {
    if (registry) registry->restore(project);
    throw;
  }
  if (!registry) {
    try {
      holder::project::mark_deleted_here(path_from_utf8(project.root_path));
    } catch (const std::exception& error) {
      // It is deleted all the same. Only losing the database would bring it back.
      spdlog::warn("Can't note that {} was deleted: {}", project.root_path, error.what());
    }
  }
  return to_project(project);
}

holder::home::KeptFolders kept_folders(const holder_context& context) {
  return [&context](const std::string& project_id) -> std::vector<std::filesystem::path> {
    if (context.registry_path.empty()) return {};
    return holder::core::ProjectRegistry(context.registry_path).removed_roots(project_id);
  };
}

MissingProjectReason reason_of(holder::home::MissingReason reason) {
  using holder::home::MissingReason;
  switch (reason) {
  case MissingReason::RemovedHere:
    return MissingProjectReason::RemovedHere;
  case MissingReason::NeverSynced:
    return MissingProjectReason::NeverSynced;
  case MissingReason::NotFetched:
    return MissingProjectReason::NotFetched;
  case MissingReason::CannotOpen:
    break;
  }
  return MissingProjectReason::CannotOpen;
}

MissingProject to_missing_project(holder::home::MissingProject project) {
  return {
      std::move(project.project_id),
      std::move(project.name),
      reason_of(project.reason),
      project.can_be_opened,
      std::move(project.error)
  };
}

} // namespace

std::vector<MissingProject> list_missing_projects(holder_context& context, bool removed) {
  return with_contract_errors([&] {
    std::vector<MissingProject> out;
    for (auto& project : holder::home::missing_projects(context.db, kept_folders(context), removed))
      out.push_back(to_missing_project(std::move(project)));
    return out;
  });
}

Project open_missing_project(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    std::optional<holder::git::RealGitOps> own_git;
    auto& git = context.git != nullptr ? *context.git : own_git.emplace();
    const auto opened = holder::home::open_missing_project(
        context.db,
        &context.fts,
        git,
        project_id,
        kept_folders(context),
        now_epoch_seconds()
    );
    if (!opened) throw NotFound("project isn't in Home's list: " + project_id);
    // It is no longer one that was removed.
    if (!context.registry_path.empty())
      holder::core::ProjectRegistry(context.registry_path).restore(*opened);
    return to_project(*opened);
  });
}

MissingProject remove_missing_project(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    std::optional<holder::git::RealGitOps> own_git;
    auto& git = context.git != nullptr ? *context.git : own_git.emplace();
    auto project = holder::home::remove_missing_project(
        context.db,
        git,
        project_id,
        kept_folders(context),
        now_epoch_seconds()
    );
    if (!project) throw NotFound("project isn't in Home's list: " + project_id);
    return to_missing_project(std::move(*project));
  });
}

namespace {

// This device's sign-ins for the places Home keeps its files.
void keep_storage_logins(holder_context& context, const std::string& from, const std::string& to) {
  if (!context.secret_store) return;
  holder::resource::LocationBindingStore logins(*context.secret_store);
  for (const auto& location : holder::resource::LocationRepo(context.db).list(from)) {
    const auto login = logins.get(from, location.location_id);
    if (!login || logins.get(to, location.location_id)) continue;
    logins.bind(
        to,
        location.location_id,
        *login,
        logins.preview(from, location.location_id).value_or(""),
        now_epoch_seconds()
    );
  }
  const auto preferred = logins.preferred(from);
  if (preferred && !logins.preferred(to)) logins.set_preferred(to, *preferred, now_epoch_seconds());
}

// See use_project_as_home in the contract. When not [online] it only finishes one that had begun,
// and leaves what needs the network to the next sync.
void merge_home(holder_context& context, const std::string& project_id, bool online) {
  std::optional<holder::git::RealGitOps> own_git;
  if (context.git == nullptr) holder::capi::set_git_credentials(context, own_git.emplace());
  auto& git = context.git != nullptr ? *context.git : *own_git;
  std::optional<holder::model::Project> forgotten;
  try {
    const bool told = online && holder::home::tell_other_devices(
                                    context.db,
                                    &context.fts,
                                    git,
                                    project_id,
                                    now_epoch_seconds()
                                );
    std::function<void()> send;
    if (online)
      send = [&] {
        holder::home::push_own_home(context.db, &context.fts, git, now_epoch_seconds());
      };
    const auto use = [&] {
      holder::home::use_home(
          context.db,
          &context.fts,
          git,
          project_id,
          [&](const holder::model::Project& replaced) {
            keep_storage_logins(context, replaced.project_id, project_id);
            // First, so that a rebuild never looks for the folder that is about to go.
            if (context.registry_path.empty()) return;
            holder::core::ProjectRegistry(context.registry_path).forget(replaced);
            forgotten = replaced;
          },
          now_epoch_seconds(),
          send
      );
    };
    // That can only push. If another device sent something in between, this one has to pull
    // first.
    constexpr int kTries = 3;
    for (int left = kTries;; --left) {
      try {
        use();
        break;
      } catch (const holder::home::NotSentYet&) {
        if (left == 1 || !online) throw;
        holder::home::sync_own_home(context.db, &context.fts, git, now_epoch_seconds());
      }
    }
    if (told) {
      // The other devices may look for it at any moment. If this fails, the next sync sends it.
      try {
        (void)holder::sync::run_project_sync(
            context.db,
            &context.fts,
            git,
            project_id,
            {.pull = false, .push = true, .branch = "", .now = now_epoch_seconds()}
        );
      } catch (const std::exception& error) {
        spdlog::warn("Can't send the Home that is left yet: {}", error.what());
      }
    }
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  } catch (...) {
    // It is still here, and in use.
    if (forgotten) holder::core::ProjectRegistry(context.registry_path).restore(*forgotten);
    throw;
  }
  holder::capi::settle_project_list(context);
}

} // namespace

Project use_project_as_home(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    find(context, project_id);
    merge_home(context, project_id, true);
    return to_project(find(context, project_id));
  });
}

std::vector<ProjectCardActivity> list_project_activity(holder_context& context) {
  return with_contract_errors([&] {
    holder::card::CardRepo cards(context.db);
    std::vector<ProjectCardActivity> out;
    for (const auto& project : holder::project::ProjectRepo(context.db).list())
      out.push_back(
          {project.project_id,
           cards.count_listed(project.project_id),
           cards.last_change_at(project.project_id)}
      );
    return out;
  });
}

std::vector<ProjectListItem> list_projects(
    holder_context& context,
    std::optional<std::string> name,
    std::optional<long long> updated_after,
    std::optional<long long> updated_before,
    std::optional<ListProjectsOrder> order,
    std::int32_t limit,
    std::int32_t offset,
    bool include_card_counts
) {
  return with_contract_errors([&] {
    return list(
        context,
        name,
        updated_after,
        updated_before,
        order,
        limit,
        offset,
        include_card_counts
    );
  });
}

HomeProject ensure_home_project(holder_context& context) {
  return with_contract_errors([&] {
    holder::capi::finish_home_at_start(context);
    const auto created = holder::project::ensure_default_project(
        context.db,
        holder::identity::uuid_v4,
        context.projects_root,
        &context.fts,
        context.git
    );
    if (!created) return HomeProject{};
    if (!context.registry_path.empty())
      holder::core::ProjectRegistry(context.registry_path).restore(*created);
    return HomeProject{to_project(*created)};
  });
}

Project import_project(holder_context& context, std::string project_root) {
  return with_contract_errors([&] {
    try {
      return to_project(holder::project::import_project_into_empty_database(
          context.db,
          context.fts,
          context.data_dir,
          path_from_utf8(project_root)
      ));
    } catch (const std::invalid_argument& error) {
      throw InvalidArgument(error.what());
    }
  });
}

Project get_project(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    return to_project(find(context, project_id));
  });
}

Project create_project(holder_context& context, const NewProject& project) {
  return with_contract_errors([&] {
    return create(context, project, false);
  });
}

Project create_backup_project(holder_context& context, const NewProject& project) {
  return with_contract_errors([&] {
    return create(context, project, true);
  });
}

Project update_project(
    holder_context& context,
    std::string project_id,
    const ProjectUpdate& request
) {
  return with_contract_errors([&] {
    const auto updated = update(context, project_id, request);
    holder::capi::settle_project_list(context);
    return updated;
  });
}

ProjectSettings get_project_settings(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    return settings(context, project_id);
  });
}

ProjectSettings update_project_settings(
    holder_context& context,
    std::string project_id,
    const ProjectSettingsUpdate& request
) {
  return with_contract_errors([&] {
    return change_settings(context, project_id, request);
  });
}

Project delete_project(holder_context& context, std::string project_id) {
  return with_contract_errors([&] {
    return remove(context, project_id);
  });
}

} // namespace holder::contract

void holder::capi::finish_home_at_start(holder_context& context) {
  try {
    if (const auto home = holder::home::home_to_finish(context.db))
      holder::contract::merge_home(context, *home, false);
  } catch (const std::exception& error) {
    spdlog::warn("Can't finish merging Home yet: {}", error.what());
  }
}
