#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "git/GitRepo.h"
#include "github/SignInCredentials.h"
#include "http_test_helpers.h"
#include "storage_http_test_server.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace github = holder::github;
namespace git = holder::git;
using holder::test::StorageHttpTestServer;

namespace {

struct OneSecret : holder::privacy::SecretStore {
  std::optional<std::string> secret;
  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string&)
      const override {
    if (!secret) return std::nullopt;
    return holder::privacy::StoredSecret{{}, *secret};
  }
  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }
  void set(
      const std::string&,
      const std::string&,
      const std::string& value,
      const std::string&,
      long long,
      long long
  ) override {
    secret = value;
  }
  void remove(const std::string&, const std::string&) override { secret.reset(); }
};

// Has an address for the person signed in, and counts what it's asked.
struct SignedIn : git::GitCredentialProvider {
  std::optional<std::string> address;
  int operations = 0;
  void begin_operation() override { ++operations; }
  std::optional<std::string> signed_in_url(const std::string&) override { return address; }
  bool acquire(git_credential**, const char*, const char*, unsigned int) override { return false; }
};

struct Repositories {
  const std::filesystem::path dir = holder::test::make_temp_dir();
  const std::string theirs = (dir / "theirs.git").string();
  const std::string own = (dir / "own.git").string();
  std::shared_ptr<SignedIn> credentials = std::make_shared<SignedIn>();
  git::GitRepo repo;

  Repositories() {
    git_libgit2_init();
    for (const auto& path : {theirs, own}) {
      git_repository* made = nullptr;
      REQUIRE(git_repository_init(&made, path.c_str(), 1) == 0);
      git_repository_free(made);
    }
    repo.open_or_init(dir / "local");
    repo.write_file("card.md", "milk");
    repo.stage_path("card.md");
    repo.commit("Add a card");
    repo.set_credential_provider(credentials);
  }
  ~Repositories() { git_libgit2_shutdown(); }

  static bool has_branches(const std::string& path) {
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(std::filesystem::path(path) / "refs/heads"))
      if (entry.is_regular_file()) return true;
    return false;
  }
};

} // namespace

TEST_CASE("GitHub repositories are reached as the person signed in", "[github][sync]") {
  git_libgit2_init();
  OneSecret secrets;
  secrets.secret = nlohmann::json{
      {"account_id", 2},
      {"login", "bob"},
      {"access_token", "access-1"},
      {"refresh_token", "refresh-1"},
      {"expires_at", 0},
      {"rejected", false}
  }.dump();
  github::SignInOptions options;
  options.sign_in = [](const auto&, const auto&) -> github::HttpResponse {
    throw github::TransportError("no connection");
  };
  github::GitHubSignIn sign_in(secrets, options);
  const auto others = std::make_shared<SignedIn>();
  const auto credentials = github::sign_in_credentials(sign_in, others);
  const std::string address = "https://github.com/alice/notes.git";
  git_credential* made = nullptr;

  credentials->begin_operation();
  for (const auto* url :
       {"git@github.com:alice/notes.git",
        "ssh://git@github.com/alice/notes",
        "https://github.com/alice/notes"})
    CHECK(credentials->signed_in_url(url) == address);
  CHECK_FALSE(credentials->signed_in_url("git@gitlab.com:alice/notes.git"));
  CHECK_FALSE(credentials->signed_in_url("/srv/notes.git"));

  // The sign-in goes to GitHub only, and once.
  const auto password = GIT_CREDENTIAL_USERPASS_PLAINTEXT;
  CHECK_FALSE(credentials->acquire(&made, "https://github.com.evil.test/a/b", nullptr, password));
  CHECK_FALSE(credentials->acquire(&made, "http://github.com/alice/notes", nullptr, password));
  CHECK_FALSE(
      credentials->acquire(&made, "git@github.com:alice/notes.git", "git", GIT_CREDENTIAL_SSH_KEY)
  );
  REQUIRE(credentials->acquire(&made, address.c_str(), nullptr, password));
  CHECK(std::string(git_credential_get_username(made)) == "x-access-token");
  CHECK(
      std::string(reinterpret_cast<git_credential_userpass_plaintext*>(made)->password) ==
      "access-1"
  );
  git_credential_free(made);
  CHECK_FALSE(credentials->acquire(&made, address.c_str(), nullptr, password));

  // Without a sign-in, whatever else there is.
  CHECK(credentials->signed_in_url(address));
  credentials->begin_operation();
  CHECK_FALSE(credentials->acquire(&made, address.c_str(), nullptr, password));
  CHECK(others->operations == 2);

  // Their changes there carry their name, and an address that doesn't give away their own.
  const auto author = github::signed_in_author(sign_in, "git@github.com:alice/notes.git");
  REQUIRE(author);
  CHECK(author->name == "bob");
  CHECK(author->email == "2+bob@users.noreply.github.com");
  CHECK_FALSE(github::signed_in_author(sign_in, "git@gitlab.com:alice/notes.git"));
  // One only here may be shared later, and then shows who wrote it from the start.
  CHECK(github::signed_in_author(sign_in, "").value().name == "bob");

  sign_in.sign_out();
  CHECK_FALSE(credentials->signed_in_url(address));
  CHECK_FALSE(github::signed_in_author(sign_in, address));
  CHECK_FALSE(github::signed_in_author(sign_in, ""));
  git_libgit2_shutdown();
}

TEST_CASE("Syncing as the person signed in leaves the saved address alone", "[github][sync]") {
  Repositories f;
  f.credentials->address = f.theirs;
  f.repo.set_remote("origin", f.own);
  CHECK(f.repo.push_branch("origin", "", true, f.own).status == git::PushStatus::Pushed);
  CHECK(Repositories::has_branches(f.theirs));
  CHECK_FALSE(Repositories::has_branches(f.own));
  CHECK(f.repo.probe_remote("origin").remote_has_head);
  f.repo.fetch_remote("origin", f.own);
  CHECK(f.repo.effective_remote_url("origin") == f.own);
}

TEST_CASE("Someone GitHub refuses can still sync with a key", "[github][sync]") {
  Repositories f;
  const auto status = GENERATE(401U, 403U, 404U);
  CAPTURE(status);
  StorageHttpTestServer server([&](const auto&) {
    auto answer = StorageHttpTestServer::response(status);
    if (status == 401U)
      answer.insert(answer.find("\r\n"), "\r\nWWW-Authenticate: Basic realm=\"x\"");
    return answer;
  });
  f.credentials->address = server.endpoint() + "/alice/notes.git";

  f.repo.set_remote("origin", f.own);
  CHECK(f.repo.push_branch("origin", "", true).status == git::PushStatus::Pushed);
  CHECK(Repositories::has_branches(f.own));
  f.repo.fetch_remote("origin");
  CHECK(f.repo.probe_remote_url(f.own).status == git::RemoteProbeStatus::Reachable);

  // Refused both ways.
  if (status == 401U) {
    const auto refused = f.repo.probe_remote_url(server.endpoint() + "/own.git");
    CHECK(refused.status == git::RemoteProbeStatus::AuthFailed);
    CHECK(refused.error_message.find("the account signed in here") != std::string::npos);
  }
}

TEST_CASE("Being offline isn't taken for being refused", "[github][sync]") {
  Repositories f;
  {
    StorageHttpTestServer closed([](const auto&) {
      return StorageHttpTestServer::response(500);
    });
    f.credentials->address = closed.endpoint() + "/alice/notes.git";
  }
  f.repo.set_remote("origin", f.own);
  CHECK(f.repo.push_branch("origin", "", true).status != git::PushStatus::Pushed);
  CHECK_FALSE(Repositories::has_branches(f.own));
  CHECK_THROWS(f.repo.fetch_remote("origin"));
}
