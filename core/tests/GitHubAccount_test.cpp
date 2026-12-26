#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "git/CommitAuthor.h"
#include "git/GitHubAccount.h"
#include "git/GitOps.h"
#include "holder/holder_api.h"

#include <git2.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace git = holder::git;

namespace {

struct Account : git::GitHubAccount {
  std::optional<std::string> token = "access-1";
  bool fails = false;
  std::optional<std::string> access_token() override {
    if (fails) throw std::runtime_error("no connection");
    return token;
  }
  std::optional<git::GitHubLogin> login() override {
    return token ? std::optional(git::GitHubLogin{2, "bob"}) : std::nullopt;
  }
};

// The SSH key a device has besides, which counts what it's asked.
struct Key : git::GitCredentialProvider {
  int operations = 0;
  int asked = 0;
  void begin_operation() override { ++operations; }
  bool acquire(git_credential**, const char*, const char*, unsigned int) override {
    ++asked;
    return false;
  }
};

char* copy(const std::string& text) {
  auto* out = static_cast<char*>(std::malloc(text.size() + 1));
  std::memcpy(out, text.c_str(), text.size() + 1);
  return out;
}

// What a C host has: who is signed in, and how often it was let go.
struct Host {
  std::optional<std::string> account = "2+bob";
  bool fails = false;
  int destroyed = 0;

  int install() {
    const holder_git_sign_in_callbacks callbacks{
        +[](void* data, char** out, char**) -> int {
          if (static_cast<Host*>(data)->account) *out = copy("access-1");
          return 0;
        },
        +[](void* data, char** out, char** error) -> int {
          const auto& host = *static_cast<Host*>(data);
          if (host.fails) {
            *error = copy("the sign-in can't be read");
            return 1;
          }
          if (host.account) *out = copy(*host.account);
          return 0;
        }
    };
    return holder_register_git_sign_in(
        &callbacks,
        this,
        +[](void* data) {
          ++static_cast<Host*>(data)->destroyed;
        },
        nullptr
    );
  }
  ~Host() { holder::contract::register_git_sign_in(nullptr); }
};

} // namespace

TEST_CASE("A GitHub repository is recognised in a project's remote", "[git][github]") {
  for (const auto* remote :
       {"git@github.com:alice/notes.git",
        "git@github.com:alice/notes",
        "git@github.com:alice/notes.git/",
        "ssh://git@github.com/alice/notes.git",
        "ssh://git@ssh.github.com:443/alice/notes.git",
        "https://github.com/alice/notes",
        "https://alice@github.com/alice/notes.git",
        "https://alice:token@GitHub.com:443/alice/notes.git",
        "SSH://git@GitHub.com:22/alice/notes.git",
        "org-1@github.com:alice/notes.git"}) {
    CAPTURE(remote);
    CHECK(git::github_repository(remote) == "alice/notes");
  }
  for (const auto* remote :
       {"",
        "/srv/git/notes",
        "git@gitlab.com:alice/notes.git",
        "https://github.com.example/alice/notes",
        "https://github.com@example.com/alice/notes",
        "https://github.com:8443/alice/notes",
        "git@example.com:github.com/notes",
        "/srv/git@github.com:alice/notes",
        "file:///github.com/alice/notes",
        "https://example.com/github.com/alice/notes",
        "git@github.com:notes",
        "git@github.com:alice/team/notes"}) {
    CAPTURE(remote);
    CHECK_FALSE(git::github_repository(remote).has_value());
  }
}

TEST_CASE("Git signs in to GitHub first and falls back to the key", "[git][github]") {
  git_libgit2_init();
  const auto account = std::make_shared<Account>();
  const auto key = std::make_shared<Key>();
  const auto credentials = git::github_credentials(account, key);
  const std::string address = "https://github.com/alice/notes.git";
  const auto password = GIT_CREDENTIAL_USERPASS_PLAINTEXT;
  git_credential* made = nullptr;

  credentials->begin_operation();
  CHECK(key->operations == 1);
  CHECK(credentials->signed_in_url("git@github.com:alice/notes.git") == address);
  CHECK_FALSE(credentials->signed_in_url("git@gitlab.com:alice/notes.git"));
  CHECK_FALSE(credentials->acquire(&made, "https://github.com.evil.test/a/b", nullptr, password));
  CHECK(key->asked == 1);
  REQUIRE(credentials->acquire(&made, address.c_str(), nullptr, password));
  CHECK(std::string(git_credential_get_username(made)) == "x-access-token");
  git_credential_free(made);
  made = nullptr;
  // Asked again after a refusal: the key's turn.
  CHECK_FALSE(credentials->acquire(&made, address.c_str(), nullptr, password));
  CHECK(key->asked == 2);

  SECTION("signed out") { account->token.reset(); }
  SECTION("the sign-in can't be used") { account->fails = true; }
  CHECK_FALSE(credentials->signed_in_url(address));
  git_libgit2_shutdown();
}

TEST_CASE("A C host's sign-in names changes to projects on GitHub", "[capi][git][github]") {
  Host host;
  REQUIRE(host.install() == HOLDER_OK);
  const auto author = git::commit_author_for("git@github.com:alice/notes.git");
  REQUIRE(author);
  CHECK(author->name == "bob");
  CHECK(author->email == "2+bob@users.noreply.github.com");
  CHECK(git::commit_author_for("").value().name == "bob"); // not shared yet
  CHECK_FALSE(git::commit_author_for("git@gitlab.com:alice/notes.git"));

  host.account.reset();
  CHECK_FALSE(git::commit_author_for(""));
  for (const auto* unusable : {"", "bob", "+bob", "2+", "0+bob", "-2+bob", "2bob"}) {
    CAPTURE(unusable);
    host.account = unusable;
    CHECK_FALSE(git::commit_author_for(""));
  }
  host.account = "2+bob";
  host.fails = true;
  CHECK_FALSE(git::commit_author_for(""));

  Host next;
  next.account = "3+carol";
  REQUIRE(next.install() == HOLDER_OK);
  CHECK(host.destroyed == 1);
  CHECK(git::commit_author_for("").value().name == "carol");
  holder::contract::register_git_sign_in(nullptr);
  CHECK(next.destroyed == 1);
  CHECK_FALSE(git::commit_author_for(""));
}
