#include "github/DeviceKeys.h"

#include "api/support/Time.h"
#include "git/EcdsaDerSigningCredentialProvider.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "github/DeviceRequestMonitor.h"
#include "github/GitHubClient.h"
#include "platform/Fs.h"

#include <git2.h>
#include <nlohmann/json.hpp>
#include <openssl/bio.h>
#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace holder::github {
namespace {

constexpr const char* kService = "holder.github-device-key";
constexpr std::string_view kKeyType = "ecdsa-sha2-nistp256";

using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Bio = std::unique_ptr<BIO, decltype(&BIO_free)>;

Key new_key() {
  Key key(EVP_EC_gen("P-256"), EVP_PKEY_free);
  if (!key) throw std::runtime_error("Couldn't make an SSH key.");
  return key;
}

std::string to_pem(EVP_PKEY* key) {
  const Bio out(BIO_new(BIO_s_mem()), BIO_free);
  if (!out || PEM_write_bio_PrivateKey(out.get(), key, nullptr, nullptr, 0, nullptr, nullptr) != 1)
    throw std::runtime_error("Couldn't write an SSH key.");
  char* text = nullptr;
  const auto size = BIO_get_mem_data(out.get(), &text);
  return {text, static_cast<std::size_t>(size)};
}

Key from_pem(const std::string& pem) {
  const Bio in(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())), BIO_free);
  Key key(
      in ? PEM_read_bio_PrivateKey(in.get(), nullptr, nullptr, nullptr) : nullptr,
      EVP_PKEY_free
  );
  if (!key) throw std::runtime_error("This device's key for the repository can't be read.");
  return key;
}

void append(std::vector<unsigned char>& out, const unsigned char* data, std::size_t size) {
  for (const int shift : {24, 16, 8, 0})
    out.push_back(static_cast<unsigned char>((size >> shift) & 0xFF));
  out.insert(out.end(), data, data + size);
}

void append(std::vector<unsigned char>& out, std::string_view text) {
  append(out, reinterpret_cast<const unsigned char*>(text.data()), text.size());
}

// The key as SSH sends it (RFC 5656, 3.1).
std::vector<unsigned char> public_blob(EVP_PKEY* key) {
  std::array<unsigned char, 65> point{};
  std::size_t size = 0;
  if (EVP_PKEY_get_octet_string_param(
          key,
          OSSL_PKEY_PARAM_PUB_KEY,
          point.data(),
          point.size(),
          &size
      ) != 1 ||
      size != point.size() || point[0] != 0x04)
    throw std::runtime_error("Couldn't read an SSH key.");
  std::vector<unsigned char> blob;
  append(blob, kKeyType);
  append(blob, "nistp256");
  append(blob, point.data(), point.size());
  return blob;
}

std::string public_line(EVP_PKEY* key) {
  const auto blob = public_blob(key);
  std::string encoded(4 * ((blob.size() + 2) / 3) + 1, '\0');
  const int size = EVP_EncodeBlock(
      reinterpret_cast<unsigned char*>(encoded.data()),
      blob.data(),
      static_cast<int>(blob.size())
  );
  encoded.resize(static_cast<std::size_t>(size));
  return std::string(kKeyType) + " " + encoded;
}

Key stored_key(const privacy::SecretStore& secrets, const std::string& repository) {
  const auto stored = secrets.get(kService, repository);
  if (!stored) throw std::runtime_error("This device's key for the repository is gone.");
  return from_pem(stored->secret);
}

class DeviceKeyCredentials final : public git::GitCredentialProvider {
 public:
  explicit DeviceKeyCredentials(DeviceKeys& keys, const privacy::SecretStore& secrets)
      : keys_(keys),
        secrets_(secrets) {}

  void begin_operation() override {
    offered_ = false;
    others_.begin_operation();
  }

  bool acquire(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) override {
    if (!offered_ && (allowed_types & GIT_CREDENTIAL_SSH_CUSTOM) != 0U) {
      offered_ = true;
      if (offer(out, url, username_from_url, allowed_types)) return true;
    }
    return others_.acquire(out, url, username_from_url, allowed_types);
  }

 private:
  bool offer(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) {
    const auto repository = github_repository(url ? url : "");
    if (!repository || !keys_.public_key(*repository)) return false;
    try {
      // Read before it's offered, so that a keyring that's locked leaves the other keys to try.
      const auto key = stored_key(secrets_, lower(*repository));
      own_ = std::make_unique<git::EcdsaDerSigningCredentialProvider>(
          "git",
          public_blob(key.get()),
          [this, name = *repository](const unsigned char* data, std::size_t size) {
            auto signature = keys_.sign(name, data, size);
            // SSH offers a key first, and asks for a signature only once the server knows the key.
            keys_.set_accepted(name);
            return signature;
          }
      );
      return own_->acquire(out, url, username_from_url, allowed_types);
    } catch (const std::exception& error) {
      spdlog::warn("couldn't use this device's key for a repository: {}", error.what());
      return false;
    }
  }

  DeviceKeys& keys_;
  const privacy::SecretStore& secrets_;
  bool offered_ = false;
  // Kept while the connection is made: the credential it gave signs with it.
  std::unique_ptr<git::EcdsaDerSigningCredentialProvider> own_;
  git::SshAgentAndFileCredentialProvider others_;
};

} // namespace

DeviceKeys::DeviceKeys(privacy::SecretStore& secrets, std::filesystem::path path)
    : secrets_(secrets),
      path_(std::move(path)) {}

std::vector<DeviceKeys::Entry> DeviceKeys::read() const {
  const holder::core::RealFs fs;
  if (!fs.exists(path_)) return {};
  const auto body = nlohmann::json::parse(fs.read_file(path_));
  if (body.at("version") != 1) throw std::runtime_error("it was written by a newer Holder");
  std::vector<Entry> entries;
  for (const auto& item : body.at("keys")) {
    Entry entry{
        item.at("repository").get<std::string>(),
        item.at("public_key").get<std::string>(),
        std::nullopt
    };
    if (const auto& asked = item.at("asked"); !asked.is_null())
      entry.asked = asked.get<std::int32_t>();
    entry.accepted = item.value("accepted", false);
    entries.push_back(std::move(entry));
  }
  return entries;
}

void DeviceKeys::write(const std::vector<Entry>& entries) const {
  auto saved = nlohmann::json::array();
  for (const auto& entry : entries)
    saved.push_back(
        {{"repository", entry.repository},
         {"public_key", entry.public_key},
         {"asked", entry.asked ? nlohmann::json(*entry.asked) : nlohmann::json()},
         {"accepted", entry.accepted}}
    );
  const nlohmann::json body{{"version", 1}, {"keys", std::move(saved)}};
  const holder::core::RealFs fs;
  fs.create_directories(path_.parent_path());
  fs.write_file(path_, body.dump(2) + "\n");
}

std::optional<DeviceKeys::Entry> DeviceKeys::find(const std::string& repository) const {
  std::lock_guard lock(mutex_);
  try {
    const auto entries = read();
    const auto found = std::ranges::find(entries, lower(repository), &Entry::repository);
    if (found != entries.end()) return *found;
  } catch (const std::exception& error) {
    spdlog::warn("couldn't read this device's list of repository keys: {}", error.what());
  }
  return std::nullopt;
}

std::optional<std::string> DeviceKeys::public_key(const std::string& repository) const {
  const auto entry = find(repository);
  if (!entry) return std::nullopt;
  return entry->public_key;
}

std::optional<std::int32_t> DeviceKeys::asked(const std::string& repository) const {
  const auto entry = find(repository);
  return entry ? entry->asked : std::nullopt;
}

std::string DeviceKeys::ensure(const std::string& repository) {
  const auto name = lower(repository);
  std::lock_guard lock(mutex_);
  try {
    // A list that can't be read is an error here, never a reason to write over it.
    auto entries = read();
    const auto known = std::ranges::find(entries, name, &Entry::repository);
    if (known != entries.end() && secrets_.get(kService, name)) return known->public_key;
    const auto key = new_key();
    const auto now = api::support::now_epoch_seconds();
    auto line = public_line(key.get());
    secrets_.set(kService, name, to_pem(key.get()), "SSH key for " + name, now, now);
    // With a new key, an earlier request asked for one that's gone.
    if (known != entries.end()) entries.erase(known);
    entries.push_back({name, line, std::nullopt});
    write(entries);
    return line;
  } catch (const std::exception& error) {
    throw GitHubError(
        ErrorKind::KeyringUnavailable,
        std::string("Couldn't save a key for this device: ") + error.what()
    );
  }
}

void DeviceKeys::set_asked(const std::string& repository, std::int32_t issue_number) {
  std::lock_guard lock(mutex_);
  auto entries = read();
  const auto known = std::ranges::find(entries, lower(repository), &Entry::repository);
  if (known == entries.end()) return;
  known->asked = issue_number;
  known->accepted = false;
  write(entries);
}

bool DeviceKeys::accepted(const std::string& repository) const {
  const auto entry = find(repository);
  return entry && entry->accepted;
}

void DeviceKeys::set_accepted(const std::string& repository) {
  std::lock_guard lock(mutex_);
  try {
    auto entries = read();
    const auto known = std::ranges::find(entries, lower(repository), &Entry::repository);
    if (known == entries.end() || known->accepted) return;
    known->accepted = true;
    write(entries);
  } catch (const std::exception& error) {
    // Only what's said if it's removed later depends on this, so a sync goes on.
    spdlog::warn("couldn't save that a repository let this device in: {}", error.what());
  }
}

std::shared_ptr<git::GitCredentialProvider> DeviceKeys::credentials() {
  return std::make_shared<DeviceKeyCredentials>(*this, secrets_);
}

std::vector<unsigned char> DeviceKeys::sign(
    const std::string& repository,
    const unsigned char* data,
    std::size_t size
) const {
  const auto key = stored_key(secrets_, lower(repository));
  const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(
      EVP_MD_CTX_new(),
      EVP_MD_CTX_free
  );
  std::size_t length = 0;
  std::vector<unsigned char> signature;
  if (!context ||
      EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1 ||
      EVP_DigestSign(context.get(), nullptr, &length, data, size) != 1)
    throw std::runtime_error("Couldn't sign with this device's key.");
  signature.resize(length);
  if (EVP_DigestSign(context.get(), signature.data(), &length, data, size) != 1)
    throw std::runtime_error("Couldn't sign with this device's key.");
  signature.resize(length);
  return signature;
}

} // namespace holder::github
