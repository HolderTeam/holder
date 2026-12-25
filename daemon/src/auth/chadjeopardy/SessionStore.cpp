#include "auth/chadjeopardy/SessionStore.h"

#include "identity/Uuid.h"
#include "platform/Fs.h"
#include "privacy/CryptoService.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace holder::auth::chadjeopardy {
namespace {

constexpr char kKeyService[] = "holder.ai_provider_sessions";
constexpr char kKeyAccount[] = "chadjeopardy";
constexpr char kKeyId[] = "holder-ai-provider-sessions-chadjeopardy";
using Json = nlohmann::json;

Json encode(const SavedSessions& sessions) {
  auto accounts = Json::array();
  for (const auto& account : sessions.accounts) {
    accounts.push_back({
        {"client_id", account.registration.client_id},
        {"subject", account.registration.subject},
        {"email", account.email},
        {"access_token", account.tokens.access_token},
        {"refresh_token", account.tokens.refresh_token},
        {"id_token", account.tokens.id_token},
        {"scope", account.tokens.scope},
        {"expires_at", account.expires_at},
        {"needs_sign_in", account.needs_sign_in},
    });
  }
  return {
      {"version", 1},
      {"host_id", sessions.host_id},
      {"active_client_id", sessions.active_client_id},
      {"accounts", std::move(accounts)},
  };
}

SavedSessions decode(const std::string& plaintext) {
  const auto body = Json::parse(plaintext);
  if (body.at("version") != 1 || !body.at("accounts").is_array()) {
    throw std::runtime_error("Invalid sign-in data format");
  }
  SavedSessions sessions{
      body.at("host_id").get<std::string>(),
      body.at("active_client_id").get<std::string>(),
      {}
  };
  for (const auto& account : body.at("accounts")) {
    sessions.accounts.push_back({
        {account.at("client_id").get<std::string>(), account.at("subject").get<std::string>()},
        account.at("email").get<std::string>(),
        {account.at("access_token").get<std::string>(),
         account.at("refresh_token").get<std::string>(),
         account.at("id_token").get<std::string>(),
         account.at("scope").get<std::string>()},
        account.at("expires_at").get<long long>(),
        account.value("needs_sign_in", false),
    });
  }
  if (sessions.host_id.empty() ||
      (!sessions.active_client_id.empty() &&
       std::ranges::none_of(sessions.accounts, [&](const SavedSession& account) {
         return account.registration.client_id == sessions.active_client_id;
       }))) {
    throw std::runtime_error("Invalid sign-in data");
  }
  return sessions;
}

} // namespace

SessionStore::SessionStore(std::filesystem::path server_dir, privacy::SecretStore& secrets)
    : path_(std::move(server_dir) / "chadjeopardy-sessions.enc"),
      secrets_(secrets) {}

std::optional<SavedSessions> SessionStore::load() const {
  const core::RealFs fs;
  if (!fs.exists(path_)) return std::nullopt;
  // Read errors and locked keyrings must leave the encrypted data in place.
  const auto key = secrets_.get(kKeyService, kKeyAccount);
  if (!key) throw UnreadableSessionStore{};
  const auto bytes = fs.read_file(path_);
  try {
    return decode(privacy::decrypt_envelope_v1(bytes, privacy::key_from_base64(key->secret), kKeyId)
    );
  } catch (const privacy::PrivacyError& error) {
    if (error.code() == privacy::PrivacyErrorCode::EnvelopeInvalid ||
        error.code() == privacy::PrivacyErrorCode::EnvelopeMetadataMismatch ||
        error.code() == privacy::PrivacyErrorCode::KeyMaterialMissing) {
      throw UnreadableSessionStore{};
    }
    throw;
  }
}

void SessionStore::quarantine() {
  const auto key = secrets_.get(kKeyService, kKeyAccount);
  bool invalid_key = false;
  if (key) {
    try {
      (void)privacy::key_from_base64(key->secret);
    } catch (const privacy::PrivacyError& error) {
      if (error.code() != privacy::PrivacyErrorCode::EnvelopeInvalid) throw;
      invalid_key = true;
    }
  }
  auto backup = path_;
  backup += ".unreadable-" + identity::uuid_v4();
  const core::RealFs fs;
  fs.rename(path_, backup);
  if (invalid_key) {
    try {
      secrets_.remove(kKeyService, kKeyAccount);
    } catch (...) {
      fs.rename(backup, path_);
      throw;
    }
  }
}

void SessionStore::save(const SavedSessions& sessions) {
  const core::RealFs fs;
  try {
    auto key = secrets_.get(kKeyService, kKeyAccount);
    if (!key) {
      if (fs.exists(path_)) throw UnreadableSessionStore{};
      const auto encoded = privacy::key_to_base64(privacy::generate_random_key());
      const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()
      )
                           .count();
      secrets_.set(kKeyService, kKeyAccount, encoded, "", now, now);
      key = privacy::StoredSecret{{}, encoded};
    }
    fs.create_directories(path_.parent_path());
    fs.write_file(
        path_,
        privacy::encrypt_envelope_v1(
            encode(sessions).dump(),
            privacy::key_from_base64(key->secret),
            kKeyId
        )
    );
#ifndef _WIN32
    std::filesystem::permissions(
        path_,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace
    );
#endif
  } catch (const UnreadableSessionStore&) {
    throw;
  } catch (const std::exception&) {
    throw std::runtime_error("Could not save the provider sign-in");
  }
}

} // namespace holder::auth::chadjeopardy
