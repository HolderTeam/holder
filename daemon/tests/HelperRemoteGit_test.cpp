#include "git/GitRepo.h"
#include "git/HelperRemoteGit.h"
#include "git/RefMessages.h"
#include "http_test_helpers.h"
#include "storage_http_test_server.h"

#include <boost/asio.hpp>
#include <catch2/catch_test_macros.hpp>
#include <git2.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace git = holder::git;
using holder::test::StorageHttpTestServer;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {

// A project whose network operations go to a helper, and the server it shares with.
struct Project {
  const fs::path dir = holder::test::make_temp_dir();
  const std::string server = (dir / "server.git").string();
  git::GitRepo repo;

  explicit Project(git::GitHelperSettings settings = {}) {
    if (settings.program.empty()) settings.program = HOLDER_BIN_PATH;
    git_repository* made = nullptr;
    REQUIRE(git_repository_init(&made, server.c_str(), 1) == 0);
    git_repository_free(made);
    repo.open_or_init(dir / "project");
    repo.write_file("card.md", "milk");
    repo.stage_path("card.md");
    repo.commit("Add a card");
    repo.set_remote("origin", server);
    repo.set_remote_git(git::helper_remote_git(std::move(settings)));
  }
  fs::path git_dir() const { return dir / "project" / ".git"; }
};

// Takes connections and never says anything.
struct SilentServer {
  boost::asio::io_context io;
  boost::asio::ip::tcp::acceptor listener{io, {boost::asio::ip::address_v4::loopback(), 0}};
  std::string url() const {
    return "http://127.0.0.1:" + std::to_string(listener.local_endpoint().port()) + "/x.git";
  }
};

// Holder's own sign-in for a server.
struct Password final : git::GitCredentialProvider {
  std::string address;
  std::atomic<int> operations = 0;
  void begin_operation() override { ++operations; }
  std::optional<std::string> signed_in_url(const std::string&) override { return address; }
  bool acquire(git_credential** out, const char*, const char*, unsigned int) override {
    return git_credential_userpass_plaintext_new(out, "x-access-token", "secret") == 0;
  }
};

template <typename Step> std::chrono::milliseconds time(const Step& step) {
  const auto start = Clock::now();
  step();
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
}

} // namespace

TEST_CASE("A helper fetches, pushes and tests remotes as Holder does itself", "[git][helper]") {
  Project project;
  const auto pushed = project.repo.push_branch("origin", "cards", true, project.server);
  CAPTURE(pushed.error_message);
  REQUIRE(pushed.status == git::PushStatus::Pushed);
  CHECK(pushed.local_head_commit == project.repo.head_oid());
  CHECK(project.repo.push_branch("origin", "cards", true).status == git::PushStatus::UpToDate);

  project.repo.fetch_remote("origin", project.server);
  CHECK(project.repo.fetched_remote_oid_hex("origin") == project.repo.head_oid());
  const auto probed = project.repo.probe_remote_url(project.server);
  CHECK(probed.status == git::RemoteProbeStatus::Reachable);
  CHECK(probed.remote_has_head);

  // Messages between devices go through it too.
  {
    const git::RemoteGitScope helper(git::helper_remote_git({.program = HOLDER_BIN_PATH}));
    git::RefMessages messages(project.dir / "messages", project.server, "refs/holder/x", {});
    messages.send("one", "hello", 5);
    CHECK(messages.read().at("one").text == "hello");
#ifdef __linux__ // Where the server's disk can have it.
    // Somebody else can add a name that isn't UTF-8.
    std::ofstream(fs::path(project.server) / "packed-refs", std::ios::binary)
        << project.repo.head_oid().value() << " refs/holder/x/caf\xE9\n";
    CHECK(messages.read_all().size() == 2);
    CHECK(messages.names().size() == 2);
#endif
    messages.remove_all();
    CHECK(messages.read_all().empty());
  }

  // Errors arrive as the ones Holder knows.
  CHECK_THROWS_AS(
      project.repo.fetch_remote("origin", "https://example.invalid/other.git"),
      git::RemoteChangedError
  );
  CHECK_THROWS_AS(
      project.repo.push_branch("origin", "cards", false, "https://example.invalid/other.git"),
      git::RemoteChangedError
  );
  CHECK(project.repo.push_branch("nobody", "", false).status == git::PushStatus::RemoteUnset);
  CHECK_THROWS(project.repo.fetch_remote("nobody"));
  git::GitRepo other;
  other.open_or_init(project.dir / "other");
  other.set_remote("origin", project.server);
  CHECK_THROWS_AS(
      git::helper_remote_git({.program = HOLDER_BIN_PATH})
          ->fetch(
              {.git_directory = (project.dir / "other" / ".git").string(),
               .remote = "origin",
               .access = {},
               .most_bytes = 10}
          ),
      git::TransferTooBigError
  );
}

TEST_CASE("A helper reports progress", "[git][helper]") {
  Project project;
  REQUIRE(project.repo.push_branch("origin", "cards", false).status == git::PushStatus::Pushed);
  git::GitRepo other; // Without the card, so that there's something to transfer.
  other.open_or_init(project.dir / "other");
  other.set_remote("origin", project.server);
  int steps = 0;
  git::helper_remote_git({.program = HOLDER_BIN_PATH})
      ->fetch(
          {(project.dir / "other" / ".git").string(),
           "origin",
           project.server,
           {.credentials = nullptr,
            .on_progress =
                [&] {
                  ++steps;
                }}}
      );
  CHECK(steps > 0);
}

TEST_CASE("A helper signs in with what Holder answers", "[git][helper]") {
  Project project;
  std::mutex mutex;
  std::string authorization;
  StorageHttpTestServer server([&](const auto& request) {
    const std::lock_guard lock(mutex);
    const std::string sent(request[boost::beast::http::field::authorization]);
    if (!sent.empty()) authorization = sent;
    auto answer = StorageHttpTestServer::response(sent.empty() ? 401 : 404);
    if (sent.empty()) answer.insert(answer.find("\r\n"), "\r\nWWW-Authenticate: Basic realm=\"x\"");
    return answer;
  });
  const auto credentials = std::make_shared<Password>();
  credentials->address = server.endpoint() + "/alice/notes.git";
  project.repo.set_credential_provider(credentials);

  // The account can't see that repository, so it goes on to the remote's own address.
  CHECK(project.repo.push_branch("origin", "", false).status == git::PushStatus::Pushed);
  CHECK(credentials->operations == 2);
  const std::lock_guard lock(mutex);
  CHECK(authorization == "Basic eC1hY2Nlc3MtdG9rZW46c2VjcmV0"); // x-access-token:secret
}

TEST_CASE("A helper stuck on a silent server is ended", "[git][helper]") {
  Project project({.stuck_after = 1s});
  const SilentServer silent;
  const auto took = time([&] {
    const auto probed = project.repo.probe_remote_url(silent.url());
    CHECK(probed.status == git::RemoteProbeStatus::NetworkError);
    CHECK(probed.error_message == "The server stopped answering: timed out");
  });
  CHECK(took >= 1s);
  CHECK(took < 20s);

  project.repo.set_remote("origin", silent.url());
  CHECK(project.repo.push_branch("origin", "", false).status == git::PushStatus::NetworkError);
  CHECK_THROWS(project.repo.fetch_remote("origin"));
}

TEST_CASE("Closing Holder ends a helper that's still waiting", "[git][helper]") {
  std::atomic<bool> closing = false;
  Project project(
      {.stopping =
           [&] {
             return closing.load();
           },
       .closing_grace = 200ms}
  );
  const SilentServer silent;
  project.repo.set_remote("origin", silent.url());
  closing = true;
  const auto took = time([&] {
    CHECK_THROWS_AS(project.repo.fetch_remote("origin"), git::TransferStoppedError);
    CHECK_THROWS_AS(project.repo.push_branch("origin", "", false), git::TransferStoppedError);
  });
  CHECK(took < 20s);

  // Several projects that wait on such a server share the time.
  {
    const auto shared = git::helper_remote_git(
        {.program = HOLDER_BIN_PATH,
         .stopping =
             [] {
               return true;
             },
         .closing_grace = 1s}
    );
    std::vector<std::unique_ptr<Project>> projects;
    for (int i = 0; i < 6; ++i) {
      projects.push_back(std::make_unique<Project>());
      projects.back()->repo.set_remote("origin", silent.url());
      projects.back()->repo.set_remote_git(shared);
    }
    const auto all = time([&] {
      for (const auto& each : projects)
        CHECK_THROWS_AS(each->repo.fetch_remote("origin"), git::TransferStoppedError);
    });
    CHECK(all >= 1s);
    CHECK(all < 4s);
  }

  // One that needs no longer than the grace still finishes.
  Project quick(
      {.stopping =
           [] {
             return true;
           },
       .closing_grace = 60s}
  );
  CHECK(quick.repo.push_branch("origin", "", false).status == git::PushStatus::Pushed);
}

TEST_CASE("A helper that can't start fails only that operation", "[git][helper]") {
  Project project({.program = fs::path(HOLDER_BIN_PATH).parent_path() / "no-such-program"});
  CHECK_THROWS(project.repo.fetch_remote("origin"));
  CHECK(
      project.repo.probe_remote_url(project.server).status == git::RemoteProbeStatus::UnknownError
  );
  CHECK(project.repo.head_oid());
}

#ifndef _WIN32 // The helper that crashes is a shell script.
TEST_CASE("What a crashed helper leaves is cleared, and nothing else", "[git][helper]") {
  const auto dir = holder::test::make_temp_dir();
  const auto script = dir / "crashes";
  Project project({.program = script});
  const auto theirs = project.git_dir() / "refs" / "remotes" / "origin" / "theirs.lock";
  const auto left = project.git_dir() / "refs" / "remotes" / "origin" / "main.lock";
  const auto fetch_head = project.git_dir() / "FETCH_HEAD.lock";
  const auto tag = project.git_dir() / "refs" / "tags" / "v1.lock";
  const auto pack = project.git_dir() / "objects" / "pack" / "pack_git2_abc123";
  fs::create_directories(theirs.parent_path());
  std::ofstream(theirs) << "";
  {
    std::ofstream out(script);
    out << "#!/bin/sh\n";
    for (const auto& path : {left, fetch_head, tag, pack})
      out << "echo x > '" << path.string() << "'\n";
    out << "kill -9 $$\n";
  }
  fs::permissions(script, fs::perms::owner_all);

  CHECK_THROWS(project.repo.fetch_remote("origin"));
  CHECK_FALSE(fs::exists(left));
  CHECK_FALSE(fs::exists(fetch_head));
  CHECK_FALSE(fs::exists(tag));
  CHECK_FALSE(fs::exists(pack));
  CHECK(fs::exists(theirs));

  // A linked worktree's locks are with the main one's.
  git_repository* main = nullptr;
  git_worktree* made = nullptr;
  REQUIRE(git_repository_open(&main, project.git_dir().string().c_str()) == 0);
  const auto linked = (project.dir / "linked").string();
  REQUIRE(git_worktree_add(&made, main, "linked", linked.c_str(), nullptr) == 0);
  git_worktree_free(made);
  git_repository_free(main);
  git::GitRepo worktree;
  worktree.open_or_init(linked);
  worktree.set_remote_git(git::helper_remote_git({.program = script}));
  CHECK_THROWS(worktree.fetch_remote("origin"));
  CHECK_FALSE(fs::exists(left));
  CHECK_FALSE(fs::exists(pack));
  CHECK(fs::exists(theirs));
}
#endif
