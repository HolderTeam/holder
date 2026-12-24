#pragma once

#include "auth/chadjeopardy/OAuthClient.h"
#include "privacy/SecretStore.h"

#include <filesystem>
#include <optional>
#include <vector>

namespace holder::auth::chadjeopardy {

struct SavedSession {
  Registration registration;
  std::string email;
  Tokens tokens;
  long long expires_at = 0;
};

struct SavedSessions {
  std::string host_id;
  std::string active_client_id;
  std::vector<SavedSession> accounts;
};

// The daemon owns this store and serializes changes to it. Store one small key in the
// platform keyring, and atomically replace a local encrypted file when tokens rotate.
class SessionStore {
 public:
  SessionStore(std::filesystem::path server_dir, privacy::SecretStore& secrets);
  std::optional<SavedSessions> load() const;
  void save(const SavedSessions& sessions);

 private:
  std::filesystem::path path_;
  privacy::SecretStore& secrets_;
};

} // namespace holder::auth::chadjeopardy
