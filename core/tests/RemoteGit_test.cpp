#include "core_test_helpers.h"
#include "git/GitRepo.h"
#include "git/RemoteGit.h"

#include <git2.h>

#include <sstream>
#include <vector>

namespace fs = std::filesystem;
using holder::git::GitRepo;
using holder::git::PushStatus;
using holder::git::RemoteTransfer;

namespace {

void make_bare(const fs::path& path) {
  const GitRepo initialised;
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, path.generic_string().c_str(), 1) == 0);
  git_repository_free(repo);
}

void commit_file(GitRepo& repo, const std::string& path, const std::string& text) {
  repo.write_file(path, text);
  repo.stage_path(path);
  repo.commit("Change " + path);
}

std::string contents(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// A project and the server it shares with.
struct Shared {
  fs::path root = holder::test::make_temp_dir();
  std::string url = (root / "server").string();
  GitRepo repo;

  Shared() {
    make_bare(root / "server");
    repo.open_or_init(root / "project");
    repo.set_remote("origin", url);
  }
  std::string git_directory() const { return (root / "project" / ".git").generic_string(); }
};

struct FakeRemoteGit final : holder::git::RemoteGit {
  std::vector<std::string> calls;
  std::optional<std::string> branch;
  holder::git::PushResult pushed;
  std::shared_ptr<holder::git::GitCredentialProvider> credentials;

  std::optional<std::string> fetch(const RemoteTransfer& transfer) override {
    credentials = transfer.access.credentials;
    calls.push_back("fetch " + transfer.remote + " " + transfer.expected_url.value_or("any"));
    CHECK(fs::exists(fs::path(transfer.git_directory) / "HEAD"));
    return branch;
  }
  std::vector<std::string> list(const holder::git::RemoteTransfer&, const std::string&) override {
    return {};
  }
  holder::git::PushResult push(const RemoteTransfer& transfer, const std::string& to) override {
    calls.push_back("push " + transfer.remote + " " + to);
    return pushed;
  }
  holder::git::RemoteProbeResult probe(const std::string& url, const holder::git::RemoteAccess&)
      override {
    calls.push_back("probe " + url);
    return {holder::git::RemoteProbeStatus::Reachable, true, {}};
  }
};

} // namespace

TEST_CASE("Remote Git reports progress, and needs only the repository's folder", "[git][remote]") {
  Shared shared;
  commit_file(shared.repo, "card.md", "one");
  const auto config = contents(shared.root / "project" / ".git" / "config");
  const auto remote_git = holder::git::in_process_remote_git();
  int steps = 0;
  const RemoteTransfer transfer{
      shared.git_directory(),
      "origin",
      shared.url,
      {.credentials = nullptr,
       .on_progress =
           [&] {
             ++steps;
           }},
  };

  const auto pushed = remote_git->push(transfer, "cards");
  CAPTURE(pushed.error_message);
  REQUIRE(pushed.status == PushStatus::Pushed);
  CHECK(pushed.local_head_commit == shared.repo.head_oid());
  CHECK(steps > 0);

  GitRepo other;
  other.open_or_init(shared.root / "other");
  other.set_remote("origin", shared.url);
  auto fetching = transfer;
  fetching.git_directory = (shared.root / "other" / ".git").generic_string();
  steps = 0;
  remote_git->fetch(fetching);
  CHECK(steps > 0);
  CHECK(fs::exists(shared.root / "other" / ".git" / "refs" / "remotes" / "origin" / "cards"));
  CHECK_FALSE(other.head_oid());
  CHECK_FALSE(fs::exists(shared.root / "other" / "card.md"));

  // The caller sets the upstream branch, so this leaves the configuration alone.
  CHECK(contents(shared.root / "project" / ".git" / "config") == config);

  auto elsewhere = transfer;
  elsewhere.expected_url = "https://example.invalid/other.git";
  CHECK_THROWS_AS(remote_git->fetch(elsewhere), holder::git::RemoteChangedError);
  CHECK_THROWS_AS(remote_git->push(elsewhere, "cards"), holder::git::RemoteChangedError);
}

TEST_CASE("Changes the server refuses aren't pushed", "[git][remote]") {
  Shared shared;
  commit_file(shared.repo, "card.md", "one");
  REQUIRE(shared.repo.push_branch("origin", "main/old", false).status == PushStatus::Pushed);

  // The server can't have "main" beside "main/old", and says so only about that branch.
  const auto refused = shared.repo.push_branch("origin", "main", true);
  CHECK(refused.status == PushStatus::UnknownError);
  CHECK(refused.error_message.starts_with("The Git server refused the changes: "));
  CHECK(contents(shared.root / "project" / ".git" / "config").find("[branch") == std::string::npos);
  CHECK(shared.repo.push_branch("origin", "cards", false).status == PushStatus::Pushed);
}

TEST_CASE("GitRepo leaves the network to the remote Git it's given", "[git][remote]") {
  Shared shared;
  commit_file(shared.repo, "card.md", "one");
  REQUIRE(shared.repo.push_branch("origin", "cards", false).status == PushStatus::Pushed);
  REQUIRE(shared.repo.push_branch("origin", "main", false).status == PushStatus::Pushed);
  const auto config = shared.root / "project" / ".git" / "config";

  const auto fake = std::make_shared<FakeRemoteGit>();
  shared.repo.set_remote_git(fake);

  // The branch comes from the fetch, not from a guess at the ones that are there.
  fake->branch = "main";
  shared.repo.fetch_remote("origin", shared.url);
  CHECK(fake->credentials.get() == shared.repo.credential_provider_for_tests());
  CHECK(shared.repo.fetched_remote_oid_hex("origin") == shared.repo.head_oid());

  fake->pushed = {.status = PushStatus::NetworkError, .local_head_commit = "abc"};
  CHECK(shared.repo.push_branch("origin", "main", true).status == PushStatus::NetworkError);
  CHECK(contents(config).find("[branch") == std::string::npos);

  CHECK(shared.repo.probe_remote("origin").status == holder::git::RemoteProbeStatus::Reachable);
  CHECK(
      fake->calls ==
      std::vector<std::string>{
          "fetch origin " + shared.url,
          "push origin main",
          "probe " + shared.url,
      }
  );
}
