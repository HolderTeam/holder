// The contract's recovery-token operations (contract/interface/recovery.py).
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"
#include "capi/Context.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "git/RemoteAddress.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "message/HolderMessage.h"
#include "platform/PathText.h"
#include "privacy/Password.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectPaths.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"
#include "sync/UnreadProject.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace holder::contract {
namespace {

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
    const auto& payload = envelope.payload;
    if (payload.is_object() && !payload.contains("plain_project")) {
      const auto version = payload.value("version", nlohmann::json());
      if (version.is_number_integer() && version != holder::privacy::kRecoveryTokenVersion)
        throw RecoveryTokenFromAnotherVersion(
            version < holder::privacy::kRecoveryTokenVersion
                ? "This file was made by an older Holder and can't be opened any more. Make a new one."
                : "This file was made by a newer Holder. Update Holder to open it."
        );
    }
    return payload.dump();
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

void require_strong_enough(const std::string& typed) {
  std::string password;
  try {
    password = holder::privacy::normalize_password(typed);
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
  if (holder::privacy::password_characters(password) < holder::privacy::kMinPasswordCharacters)
    throw InvalidArgument(
        "the password needs at least " + std::to_string(holder::privacy::kMinPasswordCharacters) +
        " characters, not counting spaces"
    );
}

template <class Body> decltype(auto) with_recovery_errors(Body&& body) {
  try {
    return with_contract_errors(std::forward<Body>(body));
  } catch (const holder::privacy::PrivacyError& error) {
    using Code = holder::privacy::PrivacyErrorCode;
    if (error.code() == Code::RecoveryTokenInvalid)
      throw RecoveryTokenInvalid("invalid recovery token or password");
    if (error.code() == Code::PrivacyCryptoFailed)
      throw DataCorrupted(
          "recovery token cryptography failed: this device may be short of memory, so close some "
          "apps and try again"
      );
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
  const auto opened =
      plain ? holder::privacy::OpenedRecoveryToken{*plain, ""}
            : holder::privacy::open_recovery_token(request.pin, request.recovery_token);
  const auto& metadata = opened.metadata;
  holder::project::ProjectRepo repo(context.db);
  const auto now = now_epoch_seconds();
  auto project = repo.get(metadata.project_id);
  if (project && (project->privacy_mode == "encrypted_git") == metadata.plain)
    throw RecoveryTokenInvalid("that file is for a project of another kind than this device's copy"
    );
  const bool created = !project;
  const auto author = created ? holder::home::author_for_restore(context.db, metadata.project_id)
                              : std::nullopt;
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
  const bool remote_hint = metadata.git_remote_url && !metadata.git_remote_url->empty();
  bool configured = false;
  std::optional<std::string> remote_error;
  {
    const auto operation = git.lock_operation(path_from_utf8(project->root_path));
    // Read again under the lock: a remote saved while this waited must not be overwritten, and a
    // project removed meanwhile is NotFound.
    if (!created) project = find_project(context.db, metadata.project_id);
    if (author) {
      holder::git::GitRepo checkout;
      checkout.open_for_writing(path_from_utf8(project->root_path));
      checkout.inherit_save_author(*author);
    }
    if (created) repo.create(*project);
    if (metadata.plain) {
      // Only fills in a missing remote, as for an encrypted project's token.
      if (!project->git_remote_url || project->git_remote_url->empty())
        repo.update_git_remote(metadata.project_id, *metadata.git_remote_url, now);
    } else {
      holder::privacy::store_recovery_token(repo, metadata.project_id, opened, now);
      holder::sync::read_unread_projects(context.db, &context.fts);
    }

    // The remote step runs only for a token that names one, and uses the project's own remote:
    // the token's, unless this device already had one.
    const auto restored = find_project(context.db, metadata.project_id);
    const auto& remote_url = restored.git_remote_url;
    const auto pending = path_from_utf8(restored.root_path) / holder::project::kPendingRecoveryPath;
    if (remote_hint && remote_url && !remote_url->empty()) {
      git.open_or_init(path_from_utf8(restored.root_path));
      if (!holder::project::has_project_manifest(path_from_utf8(restored.root_path))) {
        // Keep the empty repository discoverable for rebuild without starting a Git history.
        holder::project::mark_import_waiting(restored);
      }
      try {
        git.set_remote("origin", *remote_url);
        configured = true;
      } catch (const std::exception& error) {
        remote_error = error.what();
      }
    } else if (!std::filesystem::exists(pending)) {
      // With a remote, a local metadata commit before the first successful pull would create an
      // unrelated history, so a later retry could not fast-forward from the hinted remote.
      holder::project::write_project_manifest(git, restored);
      git.commit("Restore encrypted project metadata");
    }
    // Before the download, during which the project may be removed from this device again.
    if (!context.registry_path.empty())
      holder::core::ProjectRegistry(context.registry_path).restore(restored);
  }

  // The key and remote are restored. The rest is an ordinary pull, which doesn't hold the
  // project's lock while it downloads.
  auto pull_status = RecoveryTokenGlobalImportResultPullStatus::NotAttempted;
  std::optional<std::string> pull_error;
  if (configured) {
    holder::sync::ProjectSyncResult synced;
    try {
      synced = holder::sync::run_project_sync(
          context.db,
          &context.fts,
          git,
          metadata.project_id,
          {.pull = true,
           .push = false,
           .push_after_failed_pull = false,
           .branch = "",
           .set_upstream = true,
           .now = now}
      );
    } catch (const std::exception&) {
      find_project(context.db, metadata.project_id); // NotFound when it was removed meanwhile.
      throw;
    }
    pull_status = synced.succeeded() ? RecoveryTokenGlobalImportResultPullStatus::Succeeded
                                     : RecoveryTokenGlobalImportResultPullStatus::Failed;
    pull_error = synced.pull.error_message;
  }
  return {
      {metadata.project_id},
      created,
      remote_hint,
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
      // Nothing secret to protect, so no password; without a remote there'd be nothing to fetch.
      if (!project.git_remote_url || project.git_remote_url->empty())
        throw InvalidArgument("set this project's remote before sharing it");
      return ProjectRecoveryTokenExportResult{
          project_id,
          "",
          wrap_recovery_key(holder::privacy::export_plain_project_token(
              project_id,
              project.name,
              *holder::git::remote_for_sharing(project.git_remote_url),
              project.id_scheme
          ))
      };
    }
    if (!project.project_key_id) throw InvalidArgument("project has no key material configured");
    require_strong_enough(request.pin);
    auto token = holder::privacy::export_recovery_token(
        project_id,
        *project.project_key_id,
        request.pin,
        project.name,
        holder::git::remote_for_sharing(project.git_remote_url),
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
    holder::sync::read_unread_projects(context.db, &context.fts);
    return ProjectRecoveryTokenImportResult{std::move(project_id)};
  });
}

RecoveryTokenGlobalImportResult import_recovery_token_global(
    holder_context& context,
    const RecoveryTokenImportRequest& request
) {
  return with_recovery_errors([&] {
    const auto result = import_global(context, request);
    holder::capi::settle_project_list(context);
    return result;
  });
}

GeneratedPassword generate_password() { return {holder::privacy::generate_password()}; }

} // namespace holder::contract
