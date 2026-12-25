#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "git/EcdsaDerSigningCredentialProvider.h"
#include "github/DeviceKeys.h"
#include "github/GitHubClient.h"
#include "http_test_helpers.h"
#include "message/SshPublicKey.h"

#include <git2.h>
#include <git2/sys/credential.h>
#include <openssl/ec.h>
#include <openssl/evp.h>

#include <algorithm>
#include <map>
#include <stdexcept>

namespace github = holder::github;

namespace {

const std::string kRepo = "alice/notes";
constexpr unsigned int kSsh = GIT_CREDENTIAL_SSH_KEY | GIT_CREDENTIAL_SSH_CUSTOM;

struct Secrets final : holder::privacy::SecretStore {
  std::map<std::string, std::string> saved;
  bool locked = false;
  mutable int reads = 0;

  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string& account)
      const override {
    ++reads;
    if (locked) throw std::runtime_error("locked");
    const auto found = saved.find(account);
    if (found == saved.end()) return std::nullopt;
    holder::privacy::StoredSecret secret;
    secret.secret = found->second;
    return secret;
  }
  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }
  void set(
      const std::string&,
      const std::string& account,
      const std::string& secret,
      const std::string&,
      long long,
      long long
  ) override {
    if (locked) throw std::runtime_error("locked");
    saved[account] = secret;
  }
  void remove(const std::string&, const std::string& account) override { saved.erase(account); }
};

struct Fixture {
  Fixture() { git_libgit2_init(); }
  ~Fixture() { git_libgit2_shutdown(); }

  const std::filesystem::path dir = holder::test::make_temp_dir();
  Secrets secrets;
  github::DeviceKeys keys{secrets, dir / "keys.json"};

  // The types of credential offered, in turn, until there are no more.
  std::vector<int> offered(const std::string& url, unsigned int allowed = kSsh) {
    const auto credentials = keys.credentials();
    credentials->begin_operation();
    std::vector<int> types;
    git_credential* next = nullptr;
    while (types.size() < 9 && credentials->acquire(&next, url.c_str(), "git", allowed)) {
      types.push_back(static_cast<int>(next->credtype));
      git_credential_free(next);
      next = nullptr;
    }
    return types;
  }
};

} // namespace

TEST_CASE("A repository's key is made once and kept in the keyring", "[github][device-keys]") {
  Fixture f;
  CHECK_FALSE(f.keys.public_key(kRepo));
  const auto key = f.keys.ensure(kRepo);
  const auto space = key.find(' ');
  CHECK(key.substr(0, space) == "ecdsa-sha2-nistp256");
  CHECK(holder::message::is_complete_ssh_key(key.substr(0, space), key.substr(space + 1)));
  CHECK(f.keys.ensure("Alice/Notes") == key);
  CHECK(f.keys.ensure("alice/other") != key); // GitHub takes a key on one repository only

  f.keys.set_asked(kRepo, 7);
  const github::DeviceKeys later(f.secrets, f.dir / "keys.json");
  CHECK(later.public_key(kRepo) == key);
  CHECK(later.asked(kRepo) == 7);
  CHECK_FALSE(later.asked("alice/other"));

  // Asking again starts afresh.
  CHECK_FALSE(later.accepted(kRepo));
  f.keys.set_accepted("Alice/Notes");
  f.keys.set_accepted("alice/none");
  CHECK(later.accepted(kRepo));
  CHECK_FALSE(later.accepted("alice/other"));
  CHECK(later.asked(kRepo) == 7);
  f.keys.set_asked(kRepo, 8);
  CHECK_FALSE(later.accepted(kRepo));

  f.secrets.saved.erase(kRepo); // the keyring was reset
  CHECK(f.keys.ensure(kRepo) != key);
  CHECK_FALSE(f.keys.asked(kRepo));

  f.secrets.locked = true;
  try {
    f.keys.ensure("alice/third");
    FAIL("it didn't throw");
  } catch (const github::GitHubError& error) {
    CHECK(error.kind == github::ErrorKind::KeyringUnavailable);
  }
}

TEST_CASE("A repository's key signs as SSH expects", "[github][device-keys]") {
  Fixture f;
  const auto line = f.keys.ensure(kRepo);
  const std::string challenge = "sign this";
  const auto* data = reinterpret_cast<const unsigned char*>(challenge.data());
  const auto signature = f.keys.sign(kRepo, data, challenge.size());
  CHECK_FALSE(
      holder::git::EcdsaDerSigningCredentialProvider::der_to_ssh_wire_signature_for_tests(signature)
          .empty()
  );

  // Checked against the public key as it's sent, whose last 65 bytes are its point.
  const auto encoded = line.substr(line.find(' ') + 1);
  std::vector<unsigned char> blob(encoded.size());
  REQUIRE(
      EVP_DecodeBlock(
          blob.data(),
          reinterpret_cast<const unsigned char*>(encoded.data()),
          static_cast<int>(encoded.size())
      ) == 105
  );
  blob.resize(104);
  EVP_PKEY* key = EVP_EC_gen("P-256");
  REQUIRE(EVP_PKEY_set1_encoded_public_key(key, blob.data() + 39, 65) == 1);
  EVP_MD_CTX* context = EVP_MD_CTX_new();
  REQUIRE(EVP_DigestVerifyInit(context, nullptr, EVP_sha256(), nullptr, key) == 1);
  CHECK(EVP_DigestVerify(context, signature.data(), signature.size(), data, challenge.size()) == 1);
  EVP_MD_CTX_free(context);
  EVP_PKEY_free(key);
}

TEST_CASE("Git tries a repository's own key, then the usual ones", "[github][device-keys]") {
  Fixture f;
  const std::string url = "git@github.com:Alice/Notes.git";
  const auto usual = f.offered(url);
  CHECK(std::ranges::find(usual, GIT_CREDENTIAL_SSH_CUSTOM) == usual.end());
  CHECK(f.secrets.reads == 0); // the keyring isn't opened for a repository without a key

  f.keys.ensure(kRepo);
  auto expected = usual;
  expected.insert(expected.begin(), GIT_CREDENTIAL_SSH_CUSTOM);
  CHECK(f.offered(url) == expected);
  CHECK(f.offered("ssh://git@github.com/alice/notes") == expected);

  f.secrets.reads = 0;
  CHECK(f.offered("git@github.com:alice/other.git") == usual);
  CHECK(f.offered("git@example.com:alice/notes.git") == usual);
  CHECK(f.secrets.reads == 0);
  f.secrets.locked = true;
  CHECK(f.offered(url) == usual);
  CHECK(f.offered(url, GIT_CREDENTIAL_USERNAME).empty());
}
