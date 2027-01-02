#include "privacy/ProjectPrivacy.h"
#include "platform/Fs.h"

#include "platform/PathText.h"
#include "privacy/CryptoService.h"
#include "privacy/Password.h"
#include "privacy/PlatformKeyring.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <sodium.h>

#if CARD_SERVER_HAVE_LIBGIT2
#include <git2.h>
#endif

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::privacy {
namespace {
constexpr const char* kRecoveryTokenWrapKeyId = "holder-recovery-token-v2";
constexpr const char* kKdfName = "Argon2id";
constexpr const char* kCipherName = "holder-privacy-envelope-v1";

// What a new file asks for, and the most that opening one will do: a file comes from somebody
// else, and mustn't be able to take all the memory or never finish.
constexpr std::int64_t kKdfMemoryKiB = 64 * 1024;
constexpr std::int64_t kKdfMaxMemoryKiB = 256 * 1024;
constexpr std::int64_t kKdfPasses = 3;
constexpr std::int64_t kKdfMaxPasses = 10;

std::vector<unsigned char> random_bytes(std::size_t n) {
  std::vector<unsigned char> out(n);
  if (RAND_bytes(out.data(), static_cast<int>(out.size())) != 1) {
    throw std::runtime_error("RAND_bytes failed"); // LCOV_EXCL_LINE
  }
  return out;
} // LCOV_EXCL_LINE

std::string b64_encode(const unsigned char* data, std::size_t len) {
  std::vector<unsigned char> out(4 * ((len + 2) / 3) + 1);
  const int written = EVP_EncodeBlock(out.data(), data, static_cast<int>(len));
  if (written <= 0) {
    throw std::runtime_error("EVP_EncodeBlock failed"); // LCOV_EXCL_LINE
  }
  return std::string(reinterpret_cast<char*>(out.data()), static_cast<std::size_t>(written));
}

std::vector<unsigned char> b64_decode(const std::string& text) {
  std::vector<unsigned char> out((text.size() * 3) / 4 + 3);
  const int written = EVP_DecodeBlock(
      out.data(),
      reinterpret_cast<const unsigned char*>(text.data()),
      static_cast<int>(text.size())
  );
  if (written < 0) {
    throw std::runtime_error("EVP_DecodeBlock failed");
  }

  std::size_t padding = 0;
  if (!text.empty() && text.back() == '=') {
    padding++;
    if (text.size() > 1 && text[text.size() - 2] == '=') {
      padding++;
    }
  }
  out.resize(static_cast<std::size_t>(written) - padding);
  return out;
}

using WrapKey = std::array<unsigned char, holder::privacy::kPrivacyKeyBytes>;

WrapKey derive_wrap_key(
    const std::string& typed,
    const std::vector<unsigned char>& salt,
    std::int64_t memory_kib,
    std::int64_t passes
) {
  static_assert(crypto_pwhash_argon2id_SALTBYTES == 16);
  if (sodium_init() < 0)
    throw PrivacyError(PrivacyErrorCode::PrivacyCryptoFailed, "failed to initialize libsodium");
  if (salt.size() != crypto_pwhash_argon2id_SALTBYTES) throw std::runtime_error("bad salt");
  auto password = normalize_password(typed);
  WrapKey key{};
  // libsodium always uses one lane.
  const int rc = crypto_pwhash_argon2id(
      key.data(),
      key.size(),
      password.data(),
      password.size(),
      salt.data(),
      static_cast<unsigned long long>(passes),
      static_cast<std::size_t>(memory_kib) * 1024,
      crypto_pwhash_argon2id_ALG_ARGON2ID13
  );
  sodium_memzero(password.data(), password.size());
  if (rc != 0) // Too little memory. LCOV_EXCL_START
    throw PrivacyError(
        PrivacyErrorCode::PrivacyCryptoFailed,
        "couldn't make a key from the password"
    );
  // LCOV_EXCL_STOP
  return key;
}

std::int64_t number_between(
    const nlohmann::json& object,
    const char* name,
    std::int64_t least,
    std::int64_t most
) {
  const auto& value = object.at(name);
  const auto number = value.is_number_integer() ? value.get<std::int64_t>() : least - 1;
  if (number < least || number > most) throw std::runtime_error(std::string("unsupported ") + name);
  return number;
}

// How a token is encrypted, authenticated with the encrypted text so that it can't be changed. Not
// the whole token: whoever sends one may add something beside it, such as a GitHub invitation.
std::string token_header(const nlohmann::json& token) {
  return nlohmann::json{
      {"version", token.at("version")},
      {"kdf", token.at("kdf")},
      {"cipher", token.at("cipher").at("name")},
  }
      .dump();
}

void store_key_test_override(
    const std::filesystem::path& dir,
    const std::string& key_id,
    const std::string& key_material_b64
) {
  std::filesystem::create_directories(dir);
  const auto out_path = dir / (key_id + ".key");
  std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
  if (!out) {
    throw std::runtime_error("failed to open test keystore file: " + path_to_utf8(out_path));
  }
  out << key_material_b64;
}

PlatformKeyringSecretRef project_key_ref(const std::string& project_id, const std::string& key_id) {
  return PlatformKeyringSecretRef{
      .kind = PlatformKeyringSecretKind::ProjectKey,
      .service = "org.holder.ProjectKey",
      .account = key_id,
      .project_id = project_id,
  };
}

// The keys a ProjectKeyScope keeps, by (project ID, key ID), and how many scopes are open.
struct ProjectKeyCache {
  int depth = 0;
  std::map<std::pair<std::string, std::string>, std::string> keys;
};

ProjectKeyCache& project_key_cache() {
  thread_local ProjectKeyCache cache;
  return cache;
}

void wipe(std::string& secret) {
  if (!secret.empty()) OPENSSL_cleanse(secret.data(), secret.size());
}

void forget_cached_key(const std::string& project_id, const std::string& key_id) {
  auto& cache = project_key_cache();
  const auto found = cache.keys.find({project_id, key_id});
  if (found == cache.keys.end()) return;
  wipe(found->second);
  cache.keys.erase(found);
}

void store_key_material(
    const std::string& project_id,
    const std::string& key_id,
    const std::string& key_material_b64
) {
  forget_cached_key(project_id, key_id);
  if (const char* test_dir = std::getenv("HOLDER_TEST_KEYSTORE_DIR")) {
    store_key_test_override(std::filesystem::path(test_dir), key_id, key_material_b64);
    return;
  }

  platform_keyring_store_secret(
      project_key_ref(project_id, key_id),
      "Holder project key " + key_id,
      key_material_b64
  );
}

std::string fetch_key_material(const std::string& project_id, const std::string& key_id) {
  if (const char* test_dir = std::getenv("HOLDER_TEST_KEYSTORE_DIR")) {
    const auto in_path = std::filesystem::path(test_dir) / (key_id + ".key");
    std::ifstream in(in_path, std::ios::binary);
    if (!in) {
      throw PrivacyError(
          PrivacyErrorCode::KeyMaterialMissing,
          "project key material not found in test keystore: " + path_to_utf8(in_path)
      );
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
  }

  if (!platform_keyring_supported()) { // LCOV_EXCL_LINE: exercised by no-platform-keyring builds.
    // LCOV_EXCL_START
    throw PrivacyError(
        PrivacyErrorCode::KeyringUnavailable,
        "platform keyring support not available and HOLDER_TEST_KEYSTORE_DIR not set"
    );
    // LCOV_EXCL_STOP
  }

  const auto result = platform_keyring_lookup_secret(project_key_ref(project_id, key_id));
  if (result.error_message.has_value()) {
    throw PrivacyError(PrivacyErrorCode::KeyringUnavailable, *result.error_message);
  }
  if (!result.secret.has_value()) {
    throw PrivacyError(
        PrivacyErrorCode::KeyMaterialMissing,
        "project key material not found in platform keyring"
    );
  }
  return result.secret.value();
} // LCOV_EXCL_LINE

std::string load_key_material(const std::string& project_id, const std::string& key_id) {
  auto& cache = project_key_cache();
  if (cache.depth == 0) return fetch_key_material(project_id, key_id);
  const auto key = std::make_pair(project_id, key_id);
  if (const auto found = cache.keys.find(key); found != cache.keys.end()) return found->second;
  auto material = fetch_key_material(project_id, key_id);
  cache.keys.emplace(key, material);
  return material;
}

bool has_envelope_header(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  std::string first_line;
  std::getline(in, first_line);
  return first_line == "HolderPriv1" || first_line == "HolderPriv1\r";
}

bool starts_with(const std::string& text, const std::string& prefix) {
  return text.rfind(prefix, 0) == 0;
}

void write_privacy_meta(
    const std::filesystem::path& repo_root,
    const std::string& project_id,
    const std::string& key_id
) {
  holder::core::require_no_link_below(repo_root, ".holder/privacy.json");
  const auto path = repo_root / ".holder" / "privacy.json";
  std::filesystem::create_directories(path.parent_path());
  nlohmann::json body = {
      {"version", 1}, // LCOV_EXCL_LINE
      {"project_id", project_id},
      {"key_id", key_id},
      {"mode", "encrypted_git"},
  };
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    throw std::runtime_error("failed to write privacy metadata file: " + path_to_utf8(path));
  }
  out << body.dump(2) << '\n';
}

OpenedRecoveryToken decrypt_recovery_payload(
    const std::string& pin,
    const std::string& token_json
) {
  const auto token = nlohmann::json::parse(token_json);
  number_between(token, "version", kRecoveryTokenVersion, kRecoveryTokenVersion);

  const auto& kdf = token.at("kdf");
  const auto& cipher = token.at("cipher");
  if (kdf.at("name") != kKdfName || cipher.at("name") != kCipherName)
    throw std::runtime_error("unsupported encryption");
  number_between(kdf, "lanes", 1, 1);
  auto wrap_key = derive_wrap_key(
      pin,
      b64_decode(kdf.at("salt_b64").get<std::string>()),
      number_between(kdf, "memory_kib", kKdfMemoryKiB, kKdfMaxMemoryKiB),
      number_between(kdf, "passes", kKdfPasses, kKdfMaxPasses)
  );
  const auto decrypted_payload = holder::privacy::decrypt_envelope_v1(
      cipher.at("wrapped").get<std::string>(),
      wrap_key,
      kRecoveryTokenWrapKeyId,
      token_header(token)
  );
  sodium_memzero(wrap_key.data(), wrap_key.size());
  const auto payload = nlohmann::json::parse(decrypted_payload);

  OpenedRecoveryToken out;
  out.metadata.project_id = payload.at("project_id").get<std::string>();
  out.metadata.project_key_id = payload.at("project_key_id").get<std::string>();
  if (payload.contains("project_name") && !payload.at("project_name").is_null()) {
    out.metadata.project_name = payload.at("project_name").get<std::string>();
  }
  if (payload.contains("git_remote_url") && !payload.at("git_remote_url").is_null()) {
    out.metadata.git_remote_url = payload.at("git_remote_url").get<std::string>();
  }
  if (payload.contains("id_scheme")) {
    const auto scheme = holder::model::id_scheme_from_string(
        payload.at("id_scheme").get<std::string>()
    );
    if (!scheme) throw std::runtime_error("unsupported recovery token ID scheme");
    out.metadata.id_scheme = *scheme;
  }
  out.project_key_material_b64 = payload.at("project_key_material_b64").get<std::string>();
  return out;
}

} // namespace

ProjectKeyScope::ProjectKeyScope() { ++project_key_cache().depth; }

ProjectKeyScope::~ProjectKeyScope() {
  auto& cache = project_key_cache();
  if (--cache.depth > 0) return;
  for (auto& [ids, material] : cache.keys)
    wipe(material);
  cache.keys.clear();
}

std::array<unsigned char, 32> load_project_key_bytes(
    const std::string& project_id,
    const std::string& project_key_id
) {
  return holder::privacy::key_from_base64(load_key_material(project_id, project_key_id));
}

std::string export_project_key(const std::string& project_id, const std::string& project_key_id) {
  auto key = load_key_material(project_id, project_key_id);
  (void)holder::privacy::key_from_base64(key);
  return key;
}

void import_project_key(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& key
) {
  (void)holder::privacy::key_from_base64(key);
  store_key_material(project_id, project_key_id, key);
}

void remove_project_key(const std::string& project_id, const std::string& project_key_id) {
  forget_cached_key(project_id, project_key_id);
  if (const char* test_dir = std::getenv("HOLDER_TEST_KEYSTORE_DIR")) {
    std::filesystem::remove(std::filesystem::path(test_dir) / (project_key_id + ".key"));
    return;
  }
  platform_keyring_remove_secret(project_key_ref(project_id, project_key_id));
}

void ensure_encrypted_git_setup(
    holder::git::GitOps& git,
    const std::string& root_path,
    const std::string& project_id,
    const std::string& project_key_id
) {
  const auto repo_root = path_from_utf8(root_path);
  auto operation = git.lock_operation(repo_root);
  git.open_or_init(repo_root);
  write_privacy_meta(repo_root, project_id, project_key_id);
}

std::string ensure_project_key_material(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::optional<std::string>& project_key_id,
    long long updated_at,
    const std::function<std::string()>& uuid_v4
) {
  if (project_key_id.has_value() && !project_key_id->empty()) {
    return project_key_id.value();
  }

  const std::string key_id = uuid_v4();
  const auto key = holder::privacy::generate_random_key();
  const auto key_material_b64 = holder::privacy::key_to_base64(key);
  store_key_material(project_id, key_id, key_material_b64);
  repo.update_project_key_id(project_id, key_id, updated_at);
  return key_id;
}

void ensure_encrypted_project_ready(
    holder::git::GitOps& git,
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::string& root_path,
    const std::optional<std::string>& project_key_id,
    long long updated_at,
    const std::function<std::string()>& uuid_v4
) {
  const std::string key_id =
      ensure_project_key_material(repo, project_id, project_key_id, updated_at, uuid_v4);
  ensure_encrypted_git_setup(git, root_path, project_id, key_id);
}

std::string export_recovery_token(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& pin,
    const std::optional<std::string>& project_name,
    const std::optional<std::string>& git_remote_url,
    std::optional<holder::model::IdScheme> id_scheme
) {
  const std::string key_material_b64 = load_key_material(project_id, project_key_id);
  // Validate key shape early.
  (void)holder::privacy::key_from_base64(key_material_b64);

  const auto salt = random_bytes(crypto_pwhash_argon2id_SALTBYTES);
  auto wrap_key = derive_wrap_key(pin, salt, kKdfMemoryKiB, kKdfPasses);

  nlohmann::json wrapped_payload;
  wrapped_payload["project_id"] = project_id;
  wrapped_payload["project_key_id"] = project_key_id;
  wrapped_payload["project_key_material_b64"] = key_material_b64;
  if (id_scheme) wrapped_payload["id_scheme"] = holder::model::to_string(*id_scheme);
  if (project_name.has_value()) {
    wrapped_payload["project_name"] = project_name.value();
  } else {
    wrapped_payload["project_name"] = nullptr;
  }
  if (git_remote_url.has_value()) {
    wrapped_payload["git_remote_url"] = git_remote_url.value();
  } else {
    wrapped_payload["git_remote_url"] = nullptr;
  }
  wrapped_payload["exported_at"] = static_cast<long long>(std::time(nullptr));

  nlohmann::json token;
  token["version"] = kRecoveryTokenVersion;
  token["kdf"] = {
      {"name", kKdfName},
      {"memory_kib", kKdfMemoryKiB},
      {"passes", kKdfPasses},
      {"lanes", 1},
      {"salt_b64", b64_encode(salt.data(), salt.size())},
  };
  token["cipher"] = {{"name", kCipherName}};
  token["cipher"]["wrapped"] = holder::privacy::encrypt_envelope_v1(
      wrapped_payload.dump(),
      wrap_key,
      kRecoveryTokenWrapKeyId,
      token_header(token)
  );
  sodium_memzero(wrap_key.data(), wrap_key.size());
  return token.dump();
}

namespace {

struct ReplacedKeys {
  std::mutex mutex;
  std::map<std::pair<std::string, std::string>, std::string> ids;
};

ReplacedKeys& replaced_keys() {
  static ReplacedKeys keys;
  return keys;
}

std::optional<std::string> replaced_by(const std::string& project_id, const std::string& key_id) {
  auto& keys = replaced_keys();
  const std::lock_guard lock(keys.mutex);
  const auto found = keys.ids.find({project_id, key_id});
  return found == keys.ids.end() ? std::nullopt : std::make_optional(found->second);
}

} // namespace

void key_was_replaced(
    const std::string& project_id,
    const std::string& old_key_id,
    const std::string& new_key_id
) {
  if (old_key_id == new_key_id) return;
  auto& keys = replaced_keys();
  const std::lock_guard lock(keys.mutex);
  keys.ids[{project_id, old_key_id}] = new_key_id;
}

std::string encrypt_project_blob(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& plaintext
) {
  if (const auto now = replaced_by(project_id, project_key_id))
    return encrypt_project_blob(project_id, *now, plaintext);
  try {
    const std::string key_material_b64 = load_key_material(project_id, project_key_id);
    const auto key = holder::privacy::key_from_base64(key_material_b64);
    return holder::privacy::encrypt_envelope_v1(plaintext, key, project_key_id);
  } catch (const PrivacyError&) {
    throw;
    // load_key_material/key_from_base64/encrypt_envelope_v1 only throw PrivacyError in normal flow.
    // LCOV_EXCL_START
  } catch (const std::exception& ex) {
    throw PrivacyError(
        PrivacyErrorCode::PrivacyCryptoFailed,
        std::string("failed to encrypt project blob: ") + ex.what()
    );
  }
  // LCOV_EXCL_STOP
}

std::string decrypt_project_blob(
    const std::string& project_id,
    const std::string& project_key_id,
    const std::string& envelope
) {
  if (const auto now = replaced_by(project_id, project_key_id)) {
    try {
      return decrypt_project_blob(project_id, *now, envelope);
    } catch (const PrivacyError&) {
      // From before.
    }
  }
  try {
    const std::string key_material_b64 = load_key_material(project_id, project_key_id);
    const auto key = holder::privacy::key_from_base64(key_material_b64);
    return holder::privacy::decrypt_envelope_v1(envelope, key, project_key_id);
  } catch (const PrivacyError&) {
    throw;
    // load_key_material/key_from_base64/decrypt_envelope_v1 only throw PrivacyError in normal flow.
    // LCOV_EXCL_START
  } catch (const std::exception& ex) {
    throw PrivacyError(
        PrivacyErrorCode::PrivacyCryptoFailed,
        std::string("failed to decrypt project blob: ") + ex.what()
    );
  }
  // LCOV_EXCL_STOP
}

void store_recovery_token(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const OpenedRecoveryToken& opened,
    long long updated_at
) {
  if (opened.metadata.project_id != project_id)
    throw PrivacyError(
        PrivacyErrorCode::RecoveryTokenInvalid,
        "invalid recovery token: recovery token project_id mismatch"
    );
  store_key_material(project_id, opened.metadata.project_key_id, opened.project_key_material_b64);
  repo.update_project_key_id(project_id, opened.metadata.project_key_id, updated_at);
  // A token's remote only fills in a missing one: an old token mustn't send syncing back to
  // a repository the project has moved from.
  const auto current = repo.get(project_id);
  const bool has_remote = current && current->git_remote_url && !current->git_remote_url->empty();
  const auto& remote = opened.metadata.git_remote_url;
  if (remote && !remote->empty() && !has_remote)
    repo.update_git_remote(project_id, *remote, updated_at);
}

void import_recovery_token(
    holder::project::ProjectRepo& repo,
    const std::string& project_id,
    const std::string& pin,
    const std::string& token_json,
    long long updated_at
) {
  store_recovery_token(repo, project_id, open_recovery_token(pin, token_json), updated_at);
}

std::string export_plain_project_token(
    const std::string& project_id,
    const std::optional<std::string>& project_name,
    const std::string& git_remote_url,
    holder::model::IdScheme id_scheme
) {
  nlohmann::json project = {
      {"project_id", project_id},
      {"git_remote_url", git_remote_url},
      {"id_scheme", holder::model::to_string(id_scheme)},
      {"exported_at", static_cast<long long>(std::time(nullptr))},
  };
  project["project_name"] = project_name ? nlohmann::json(*project_name) : nlohmann::json(nullptr);
  return nlohmann::json{{"version", 1}, {"plain_project", project}}.dump();
}

std::optional<RecoveryTokenMetadata> inspect_plain_project_token(const std::string& token_json) {
  const auto token = nlohmann::json::parse(token_json, nullptr, false);
  if (!token.is_object() || !token.contains("plain_project")) return std::nullopt;
  try {
    if (token.value("version", 0) != 1) throw std::runtime_error("unsupported version");
    const auto& project = token.at("plain_project");
    RecoveryTokenMetadata out;
    out.plain = true;
    out.project_id = project.at("project_id").get<std::string>();
    out.git_remote_url = project.at("git_remote_url").get<std::string>();
    if (out.project_id.empty() || out.git_remote_url->empty())
      throw std::runtime_error("missing project or remote");
    if (project.contains("project_name") && !project.at("project_name").is_null())
      out.project_name = project.at("project_name").get<std::string>();
    if (project.contains("id_scheme")) {
      const auto scheme = holder::model::id_scheme_from_string(
          project.at("id_scheme").get<std::string>()
      );
      if (!scheme) throw std::runtime_error("unsupported ID scheme");
      out.id_scheme = *scheme;
    }
    return out;
  } catch (const std::exception& ex) {
    throw PrivacyError(
        PrivacyErrorCode::RecoveryTokenInvalid,
        std::string("invalid project file: ") + ex.what()
    );
  }
}

OpenedRecoveryToken open_recovery_token(const std::string& pin, const std::string& token_json) {
  try {
    auto opened = decrypt_recovery_payload(pin, token_json);
    // Validate key shape before anything is stored.
    (void)holder::privacy::key_from_base64(opened.project_key_material_b64);
    return opened;
  } catch (const PrivacyError& ex) {
    // This device's trouble, such as too little memory, says nothing about the file.
    if (ex.code() == PrivacyErrorCode::PrivacyCryptoFailed) throw;
    throw PrivacyError(
        PrivacyErrorCode::RecoveryTokenInvalid,
        std::string("invalid recovery token: ") + ex.what()
    );
  } catch (const std::exception& ex) {
    throw PrivacyError(
        PrivacyErrorCode::RecoveryTokenInvalid,
        std::string("invalid recovery token: ") + ex.what()
    );
  }
}

RecoveryTokenMetadata inspect_recovery_token(
    const std::string& pin,
    const std::string& token_json
) {
  return open_recovery_token(pin, token_json).metadata;
}

bool left_by_the_system(const std::string& name) {
  return name == ".DS_Store" || name.starts_with("._") || name == "Thumbs.db" ||
         name == "desktop.ini";
}

bool never_committed(const std::string& name) {
  return left_by_the_system(name) || name.starts_with(holder::core::kStagingPrefix);
}

EncryptionSafetyCheck run_encryption_safety_check(const std::string& root_path) {
  EncryptionSafetyCheck out;
  const auto project_root = path_from_utf8(root_path);
  for (const auto* directory :
       {"cards",
        "resources",
        "locations",
        "identities",
        "claims",
        "ai_messages",
        "trash/ai_messages",
        ".holder/home"}) {
    const auto protected_root = project_root / directory;
    if (!std::filesystem::exists(protected_root)) {
      continue;
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(protected_root)) {
      if (!entry.is_regular_file()) {
        continue;
      }
      if (never_committed(path_to_utf8(entry.path().filename()))) continue;
      const auto relative = path_to_generic_utf8(
          std::filesystem::relative(entry.path(), project_root)
      );
      ++out.checked_files;
      if (!has_envelope_header(entry.path())) {
        out.unsafe_paths.push_back(relative);
      }
    }
  }

  out.ok = out.unsafe_paths.empty();
  if (out.ok) {
    out.message = "Privacy safety check passed.";
  } else {
    out.message = "Privacy safety check failed: found plaintext project blobs.";
  }
  return out;
}

void assert_encryption_push_safe(const std::string& root_path) {
  const auto check = run_encryption_safety_check(root_path);
  if (!check.ok) {
    std::ostringstream oss;
    oss << check.message << " Unsafe paths:";
    for (const auto& path : check.unsafe_paths) {
      oss << ' ' << path;
    }
    throw PrivacyError(PrivacyErrorCode::EncryptionSafetyCheckFailed, oss.str());
  }
}

void assert_encryption_index_paths_safe(
    const std::string& root_path,
    const std::vector<std::string>& relative_paths
) {
#if CARD_SERVER_HAVE_LIBGIT2
  git_repository* repo = nullptr;
  const int open_rc = git_repository_open(&repo, root_path.c_str());
  if (open_rc != 0 || !repo) {
    throw PrivacyError(
        PrivacyErrorCode::EncryptionSafetyCheckFailed,
        "failed to open git repository for privacy safety check"
    );
  }

  git_index* index = nullptr;
  const int idx_rc = git_repository_index(&index, repo);
  if (idx_rc != 0 || !index) {
    git_repository_free(repo);
    throw PrivacyError(
        PrivacyErrorCode::EncryptionSafetyCheckFailed,
        "failed to load git index for privacy safety check"
    );
  }

  std::vector<std::string> unsafe_paths;
  for (const auto& rel_path : relative_paths) {
    if (!starts_with(rel_path, "cards/") && !starts_with(rel_path, "resources/") &&
        !starts_with(rel_path, "locations/") && !starts_with(rel_path, "identities/") &&
        !starts_with(rel_path, "claims/") && !starts_with(rel_path, "ai_messages/") &&
        !starts_with(rel_path, "trash/ai_messages/") && !starts_with(rel_path, ".holder/home/")) {
      continue;
    }

    const git_index_entry* entry = git_index_get_bypath(index, rel_path.c_str(), 0);
    if (!entry) {
      continue;
    }

    git_blob* blob = nullptr;
    const int blob_rc = git_blob_lookup(&blob, repo, &entry->id);
    if (blob_rc != 0 || !blob) {
      unsafe_paths.push_back(rel_path);
      continue;
    }

    const char* data = static_cast<const char*>(git_blob_rawcontent(blob));
    const size_t size = git_blob_rawsize(blob);
    bool ok = false;
    if (data && size > 0) {
      const std::string_view view(data, size);
      ok = view.rfind("HolderPriv1\n", 0) == 0 || view.rfind("HolderPriv1\r\n", 0) == 0;
    }
    git_blob_free(blob);

    if (!ok) {
      unsafe_paths.push_back(rel_path);
    }
  }

  git_index_free(index);
  git_repository_free(repo);

  if (!unsafe_paths.empty()) {
    std::ostringstream oss;
    oss << "Privacy safety check failed: staged blobs are plaintext. Unsafe paths:";
    for (const auto& p : unsafe_paths) {
      oss << ' ' << p;
    }
    throw PrivacyError(PrivacyErrorCode::EncryptionSafetyCheckFailed, oss.str());
  }
#else
  (void)root_path;
  (void)relative_paths;
  throw PrivacyError(
      PrivacyErrorCode::EncryptionSafetyCheckFailed,
      "libgit2 support is required for staged privacy safety checks"
  );
#endif
}

} // namespace holder::privacy
