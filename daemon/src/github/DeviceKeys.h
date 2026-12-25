// This device's own SSH keys for shared GitHub repositories, one for each: GitHub takes a deploy
// key on one repository only, so the computer's ordinary key could join just the first.
#pragma once

#include "git/GitCredentialProvider.h"
#include "privacy/SecretStore.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace holder::github {

// A repository is owner/repo, in any case. The private keys are in the device's keyring; the file
// says which repositories have one, so that syncing any other never opens the keyring.
class DeviceKeys {
 public:
  DeviceKeys(privacy::SecretStore& secrets, std::filesystem::path path);

  // "type base64", or nothing when this device has made none for the repository.
  std::optional<std::string> public_key(const std::string& repository) const;
  // The same, making one first if needed. Throws GitHubError when the keyring can't be used.
  std::string ensure(const std::string& repository);

  // The issue that last asked the repository's owner to add the key.
  std::optional<std::int32_t> asked(const std::string& repository) const;
  void set_asked(const std::string& repository, std::int32_t issue_number);

  // Whether GitHub has recognised the key since the owner was last asked to add it. Then it was
  // added, and if it's refused now, it was removed.
  bool accepted(const std::string& repository) const;
  void set_accepted(const std::string& repository);

  // For Git's SSH: a GitHub repository's own key when there is one, then what Holder uses for any
  // other remote. One for each GitOps, as it keeps track of what it has offered. It uses this
  // object, which has to outlive it.
  std::shared_ptr<git::GitCredentialProvider> credentials();

  // A DER ECDSA signature by the repository's key. Throws when there's no usable key.
  std::vector<unsigned char> sign(
      const std::string& repository,
      const unsigned char* data,
      std::size_t size
  ) const;

 private:
  struct Entry {
    std::string repository; // in lower case
    std::string public_key;
    std::optional<std::int32_t> asked;
    bool accepted = false;
  };

  std::vector<Entry> read() const;
  void write(const std::vector<Entry>& entries) const;
  std::optional<Entry> find(const std::string& repository) const;

  privacy::SecretStore& secrets_;
  std::filesystem::path path_;
  mutable std::mutex mutex_;
};

} // namespace holder::github
