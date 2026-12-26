// The contract's recovery-token operations (contract/interface/recovery.py).
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "capi/Context.h"
#include "git/GitOps.h"
#include "git/RepoSyncMetrics.h"
#include "home/Home.h"
#include "message/HolderMessage.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectPaths.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "sync/PullConflictResolution.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

namespace holder::contract {
namespace {

// A remote as it may travel in a file: an http(s) remote loses any user and password in it, which
// could be a token. Other remotes, such as git@github.com:..., name only a user.
std::optional<std::string> remote_for_sharing(const std::optional<std::string>& url) {
  if (!url) return url;
  for (const char* scheme : {"https://", "http://"}) {
    const std::string prefix = scheme;
    if (url->size() < prefix.size() ||
        !std::equal(prefix.begin(), prefix.end(), url->begin(), [](char a, char b) {
          return std::tolower(static_cast<unsigned char>(a)) ==
                 std::tolower(static_cast<unsigned char>(b));
        }))
      continue;
    const auto host_start = prefix.size();
    const auto path_start = url->find('/', host_start);
    const auto at =
        url->rfind('@', path_start == std::string::npos ? std::string::npos : path_start);
    if (at == std::string::npos || at < host_start) return url;
    return url->substr(0, host_start) + url->substr(at + 1);
  }
  return url;
}

holder::model::Project find_project(holder::platform::Db& db, const std::string& id) {
  auto project = holder::project::ProjectRepo(db).get(id);
  if (!project) throw NotFound("project not found: " + id);
  return std::move(*project);
}

// The recovery key a Holder Message carries, as the privacy layer reads it. Anything else, a
// damaged message included, is RecoveryTokenInvalid.
std::string unwrap_recovery_key(const std::string& text) {
  try {
    const auto envelope = holder::message::read(text);
    if (envelope.type != holder::message::kRecoveryKey)
      throw RecoveryTokenInvalid("that file isn't a recovery key");
    return envelope.payload.dump();
  } catch (const holder::message::MessageInvalid& error) {
    throw RecoveryTokenInvalid(std::string("that file isn't a recovery key: ") + error.what());
  }
}

// [token] wrapped as a recovery.key message. The envelope names no project: an encrypted project's
// name and ID stay inside the password-wrapped token (docs/PRIVACY_RECOVERY.md).
std::string wrap_recovery_key(const std::string& token) {
  holder::message::Envelope envelope;
  envelope.type = holder::message::kRecoveryKey;
  envelope.payload = nlohmann::json::parse(token);
  return holder::message::write(std::move(envelope));
}

template <class Body> decltype(auto) with_recovery_errors(Body&& body) {
  try {
    return with_contract_errors(std::forward<Body>(body));
  } catch (const holder::privacy::PrivacyError& error) {
    using Code = holder::privacy::PrivacyErrorCode;
    if (error.code() == Code::RecoveryTokenInvalid)
      throw RecoveryTokenInvalid("invalid recovery token or PIN");
    if (error.code() == Code::PrivacyCryptoFailed)
      throw DataCorrupted("recovery token cryptography failed");
    throw; // LCOV_EXCL_LINE - with_contract_errors maps the other six declared privacy error codes.
  }
}

RecoveryTokenGlobalImportResult import_global(
    holder_context& context,
    const RecoveryTokenImportRequest& message
) {
  auto request = message;
  request.recovery_token = unwrap_recovery_key(message.recovery_token);
  const auto plain = holder::privacy::inspect_plain_project_token(request.recovery_token);
  const auto metadata =
      plain ? *plain : holder::privacy::inspect_recovery_token(request.pin, request.recovery_token);
  holder::project::ProjectRepo repo(context.db);
  holder::project::ProjectSyncRepo sync_repo(context.db);
  const auto now = now_epoch_seconds();
  auto project = repo.get(metadata.project_id);
  if (project && (project->privacy_mode == "encrypted_git") == metadata.plain)
    throw RecoveryTokenInvalid("that file is for a project of another kind than this device's copy"
    );
  const bool created = !project;
  if (created) {
    holder::model::Project recovered;
    recovered.project_id = metadata.project_id;
    recovered.id_scheme = metadata.id_scheme;
    recovered.name = metadata.project_name && !metadata.project_name->empty()
                         ? *metadata.project_name
                         : "Recovered Project";
    recovered.privacy_mode = metadata.plain ? "plain" : "encrypted_git";
    recovered.created_at = now;
    recovered.updated_at = now;
    recovered.root_path = holder::core::unique_project_root(
        context.projects_root,
        holder::core::slugify(recovered.name),
        repo.list()
    );
    project = std::move(recovered);
  }

  std::optional<holder::git::RealGitOps> own_git;
  auto& git = context.git ? *context.git : own_git.emplace();
  if (own_git) holder::capi::set_git_credentials(context, *own_git);
  auto operation = git.lock_operation(project->root_path);
  // Read again under the lock: a remote saved while this waited must not be overwritten, and a
  // project removed meanwhile is NotFound.
  if (!created) project = find_project(context.db, metadata.project_id);
  if (created) repo.create(*project);
  if (metadata.plain) {
    // Only fills in a missing remote, as for an encrypted project's token.
    if (!project->git_remote_url || project->git_remote_url->empty())
      repo.update_git_remote(metadata.project_id, *metadata.git_remote_url, now);
  } else {
    holder::privacy::import_recovery_token(
        repo,
        metadata.project_id,
        request.pin,
        request.recovery_token,
        now
    );
  }

  // The remote step runs only for a token that names one, and uses the project's own remote: the
  // token's, unless this device already had one.
  const auto remote_url = find_project(context.db, metadata.project_id).git_remote_url;
  const bool has_remote = metadata.git_remote_url && !metadata.git_remote_url->empty() &&
                          remote_url && !remote_url->empty();
  bool configured = false;
  auto pull_status = RecoveryTokenGlobalImportResultPullStatus::NotAttempted;
  std::optional<std::string> remote_error;
  std::optional<std::string> pull_error;
  // Conflict resolution and indexing need the key and remote restored above.
  const auto restored_project = find_project(context.db, metadata.project_id);
  const auto pending = std::filesystem::path(restored_project.root_path) /
                       holder::project::kPendingRecoveryPath;
  if (has_remote) {
    git.open_or_init(restored_project.root_path);
    if (!holder::project::has_project_manifest(restored_project.root_path)) {
      // Keep the empty repository discoverable for rebuild without starting a Git history.
      std::ofstream marker(pending, std::ios::app);
      if (!marker) throw std::runtime_error("cannot mark project recovery pending");
    }
    try {
      git.set_remote("origin", *remote_url);
      configured = true;
    } catch (const std::exception& error) {
      remote_error = error.what();
    }
    if (configured) {
      try {
        holder::model::PullChanges changes;
        try {
          git.fetch_remote("origin");
          holder::sync::check_recovery_remote(git, restored_project);
          git.pull_fetched_ff_only("origin");
        } catch (const holder::git::NonFastForwardPullError& diverged) {
          holder::sync::resolve_pull_conflicts(
              context.db,
              &context.fts,
              restored_project,
              git,
              diverged,
              now,
              nullptr,
              &changes
          );
        }
        holder::sync::reconcile_index_after_pull(context.db, &context.fts, restored_project);
        holder::sync::complete_recovery_manifest(context.db, git, restored_project, now);
        pull_status = RecoveryTokenGlobalImportResultPullStatus::Succeeded;
        sync_repo.record_pull_result(
            metadata.project_id,
            "succeeded",
            true,
            std::nullopt,
            now,
            &changes
        );
      } catch (const std::exception& error) {
        pull_status = RecoveryTokenGlobalImportResultPullStatus::Failed;
        pull_error = error.what();
        sync_repo.record_pull_result(metadata.project_id, "failed", false, pull_error, now);
      }
    }
    try {
      const auto metrics =
          holder::git::inspect_repo_sync_metrics(restored_project.root_path, "origin");
      sync_repo.update_activity_counts(
          metadata.project_id,
          {.uncommitted_changes_count = metrics.uncommitted_changes_count,
           .unpushed_commits_count = metrics.unpushed_commits_count,
           .updated_at = now}
      );
    } catch (const std::exception&) {
      // Metrics are best effort; the token has already restored the key.
    }
  }

  // A local metadata commit before the first successful pull would create an unrelated
  // history, so a later retry could not fast-forward from the hinted remote.
  if (!has_remote && !std::filesystem::exists(pending)) {
    holder::project::write_project_manifest(git, restored_project);
    git.commit("Restore encrypted project metadata");
  }
  if (!context.registry_path.empty())
    holder::core::ProjectRegistry(context.registry_path).restore(restored_project);
  return {
      {metadata.project_id},
      created,
      metadata.git_remote_url && !metadata.git_remote_url->empty(),
      configured,
      remote_error,
      pull_status,
      pull_error
  };
}

} // namespace

ProjectRecoveryTokenExportResult export_project_recovery_token(
    holder_context& context,
    std::string project_id,
    const RecoveryTokenExportRequest& request
) {
  return with_recovery_errors([&] {
    const auto project = find_project(context.db, project_id);
    if (request.purpose == RecoveryTokenExportRequestPurpose::Share &&
        holder::home::is_any_home(project))
      throw Conflict(std::string(HOME_IS_PRIVATE));
    if (project.privacy_mode != "encrypted_git") {
      // Nothing secret to protect, so no PIN; without a remote there'd be nothing to fetch.
      if (!project.git_remote_url || project.git_remote_url->empty())
        throw InvalidArgument("set this project's remote before sharing it");
      return ProjectRecoveryTokenExportResult{
          project_id,
          "",
          wrap_recovery_key(holder::privacy::export_plain_project_token(
              project_id,
              project.name,
              *remote_for_sharing(project.git_remote_url),
              project.id_scheme
          ))
      };
    }
    if (!project.project_key_id) throw InvalidArgument("project has no key material configured");
    if (request.pin.empty()) throw InvalidArgument("an encrypted project's file needs a PIN");
    auto token = holder::privacy::export_recovery_token(
        project_id,
        *project.project_key_id,
        request.pin,
        project.name,
        remote_for_sharing(project.git_remote_url),
        project.id_scheme
    );
    return ProjectRecoveryTokenExportResult{
        std::move(project_id),
        *project.project_key_id,
        wrap_recovery_key(token)
    };
  });
}

ProjectRecoveryTokenImportResult import_project_recovery_token(
    holder_context& context,
    std::string project_id,
    const RecoveryTokenImportRequest& request
) {
  return with_recovery_errors([&] {
    find_project(context.db, project_id);
    const auto token = unwrap_recovery_key(request.recovery_token);
    if (holder::privacy::inspect_plain_project_token(token))
      throw RecoveryTokenInvalid("a plain project's file holds no key to restore");
    holder::project::ProjectRepo repo(context.db);
    holder::privacy::import_recovery_token(
        repo,
        project_id,
        request.pin,
        token,
        now_epoch_seconds()
    );
    return ProjectRecoveryTokenImportResult{std::move(project_id)};
  });
}

RecoveryTokenGlobalImportResult import_recovery_token_global(
    holder_context& context,
    const RecoveryTokenImportRequest& request
) {
  return with_recovery_errors([&] {
    return import_global(context, request);
  });
}

} // namespace holder::contract
