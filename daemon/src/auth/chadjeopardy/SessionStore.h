#pragma once

#include "auth/chadjeopardy/OAuthClient.h"
#include "privacy/SecretStore.h"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <vector>

namespace holder::auth::chadjeopardy {

struct SavedSession {
  Registration registration;
  std::string email;
  Tokens tokens;
  long long expires_at = 0;
  bool needs_sign_in = false;
};

struct SavedSessions {
  std::string host_id;
  std::string active_client_id;
  std::vector<SavedSession> accounts;
};

class UnreadableSessionStore : public std::runtime_error {
 public:
  UnreadableSessionStore()
      : std::runtime_error(
            "Saved sign-in data cannot be decrypted. Restart sign-in with recovery enabled."
        ) {}
};

// The daemon owns this store and serializes changes to it. Store one small key in the
// platform keyring, and atomically replace a local encrypted file when tokens rotate.
class SessionStore {
 public:
  SessionStore(std::filesystem::path server_dir, privacy::SecretStore& secrets);
  std::optional<SavedSessions> load() const;
  void save(const SavedSessions& sessions);
  void quarantine();

 private:
  std::filesystem::path path_;
  privacy::SecretStore& secrets_;
};

} // namespace holder::auth::chadjeopardy
