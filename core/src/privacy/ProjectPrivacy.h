#pragma once

#include "git/GitOps.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "project/ProjectRepo.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace holder::privacy {

std::array<unsigned char, 32> load_project_key_bytes(
    const std::string& project_id,
    const std::string& project_key_id
);

// A project's key as text. Only for Home, which keeps it encrypted.
std::string export_project_key(const std::string& project_id, const std::string& project_key_id);
void import_project_key(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& key
);
// From now on, whatever still has the old key's ID uses the new key: it may have read the project
// just before, and be waiting to save a card. Call it while holding the project's lock.
void key_was_replaced(
    const std::string& project_id,
    const std::string& old_key_id,
    const std::string& new_key_id
);
// Fine if there is none.
void remove_project_key(const std::string& project_id, const std::string& project_key_id);

struct RecoveryTokenMetadata {
  std::string project_id;
  std::string project_key_id;
  std::optional<std::string> project_name;
  std::optional<std::string> git_remote_url;
  // Tokens exported before the scheme was recorded keep the historical default.
  holder::model::IdScheme id_scheme = holder::model::IdScheme::Uuid4;
  // A plain project's token: no key, no password, and project_key_id empty.
  bool plain = false;
};

// What a file held, once its password opened it.
struct OpenedRecoveryToken {
  RecoveryTokenMetadata metadata;
  std::string project_key_material_b64;
};

struct EncryptionSafetyCheck {
  bool ok = true;
  std::size_t checked_files = 0;
  std::vector<std::string> unsafe_paths;
  std::string message;
};

void ensure_encrypted_git_setup(
    holder::git::GitOps& git,
    const std::string& root_path,
    const std::string& project_id,
    const std::string& project_key_id
);

std::string ensure_project_key_material(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::optional<std::string>& project_key_id,
    long long updated_at,
    const std::function<std::string()>& uuid_v4
);

void ensure_encrypted_project_ready(
    holder::git::GitOps& git,
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::string& root_path,
    const std::optional<std::string>& project_key_id,
    long long updated_at,
    const std::function<std::string()>& uuid_v4
);

std::string export_recovery_token(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& pin,
    const std::optional<std::string>& project_name = std::nullopt,
    const std::optional<std::string>& git_remote_url = std::nullopt,
    std::optional<holder::model::IdScheme> id_scheme = std::nullopt
);

std::string encrypt_project_blob(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& plaintext
);

std::string decrypt_project_blob(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& envelope
);

void import_recovery_token(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::string& pin,
    const std::string& token_json,
    long long updated_at
);

RecoveryTokenMetadata inspect_recovery_token(const std::string& pin, const std::string& token_json);

// Opening is slow on purpose, so open once and store what came out.
OpenedRecoveryToken open_recovery_token(const std::string& pin, const std::string& token_json);
void store_recovery_token(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const OpenedRecoveryToken& opened,
    long long updated_at
);

// The version of an encrypted project's token that this Holder writes, and the only one it opens.
constexpr int kRecoveryTokenVersion = 2;

// A plain project travels without a key or a password: its file names only the project and its
// repository, which the receiver still needs access to.
std::string export_plain_project_token(
    const std::string& project_id,
    const std::optional<std::string>& project_name,
    const std::string& git_remote_url,
    holder::model::IdScheme id_scheme
);

// The plain project a token describes; nullopt for any other token, such as an encrypted
// project's. A token that claims to be plain but is malformed is RecoveryTokenInvalid.
std::optional<RecoveryTokenMetadata> inspect_plain_project_token(const std::string& token_json);

// What a file manager leaves in a folder someone opened, such as .DS_Store. Holder never commits
// these.
bool left_by_the_system(const std::string& name);
// Those, and what Holder leaves when it is stopped while writing a file. Neither is ever committed,
// so an untracked one mustn't stop a sync.
bool never_committed(const std::string& name);
EncryptionSafetyCheck run_encryption_safety_check(const std::string& root_path);

void assert_encryption_push_safe(const std::string& root_path);

void assert_encryption_index_paths_safe(
    const std::string& root_path,
    const std::vector<std::string>& relative_paths
);

} // namespace holder::privacy
