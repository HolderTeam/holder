#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "GitRemoteTestSupport.h"
#include "core/SerialExecutor.h"
#include "git/ExecutorGitOps.h"
#include "git/GitOps.h"
#include "http_test_helpers.h"

#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace {

class RecordingGitOps final : public holder::git::GitOps {
 public:
  std::filesystem::path opened_repo;
  std::filesystem::path last_path;
  std::vector<std::filesystem::path> staged_paths;
  std::vector<std::filesystem::path> removed_paths;
  std::string last_name;
  std::string last_url;
  std::string last_message;
  std::string last_branch;
  bool last_set_upstream = false;
  std::string last_local_oid;
  std::string last_remote_oid;
  std::thread::id last_thread;

  holder::git::RemoteProbeResult probe_result{
      .status = holder::git::RemoteProbeStatus::Reachable,
      .remote_has_head = true,
      .error_message = "",
  };
  holder::git::PushResult push_result{
      .status = holder::git::PushStatus::Pushed,
      .ahead_count = 1,
      .behind_count = 0,
      .local_head_commit = "abc123",
      .error_message = "",
  };

  void open_or_init(const std::filesystem::path& repo_dir) override { opened_repo = repo_dir; }
  void write_file(const std::filesystem::path& relative_path, const std::string&) override {
    last_path = relative_path;
  }
  void stage_path(const std::filesystem::path& relative_path) override {
    staged_paths.push_back(relative_path);
    last_path = relative_path;
  }
  void remove_path(const std::filesystem::path& relative_path) override {
    removed_paths.push_back(relative_path);
    last_path = relative_path;
  }
  void commit(const std::string& message) override { last_message = message; }
  void set_remote(const std::string& name, const std::string& url) override {
    last_name = name;
    last_url = url;
  }
  void remove_remote(const std::string& name) override { last_name = name; }
  void pull_remote_ff_only(const std::string& name) override { last_name = name; }
  holder::git::RemoteProbeResult probe_remote(const std::string& name) override {
    last_name = name;
    return probe_result;
  }
  holder::git::RemoteProbeResult probe_remote_url(const std::string& url) override {
    last_url = url;
    return probe_result;
  }
  holder::git::PushResult push_branch(
      const std::string& name,
      const std::string& branch,
      bool set_upstream
  ) override {
    last_name = name;
    last_branch = branch;
    last_set_upstream = set_upstream;
    return push_result;
  }
  std::filesystem::path repo_dir() const override { return opened_repo; }
  holder::git::GitRepo::DivergedMergeResult merge_remote_taking_theirs_for_conflicts(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  ) override {
    last_name = name;
    last_local_oid = local_oid_hex;
    last_remote_oid = remote_oid_hex;
    last_thread = std::this_thread::get_id();
    return {{"cards/x.md"}};
  }
  holder::git::GitRepo::DivergedMergeResult merge_unrelated_remote_taking_theirs(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  ) override {
    last_name = name;
    last_local_oid = local_oid_hex;
    last_remote_oid = remote_oid_hex;
    last_thread = std::this_thread::get_id();
    return {{"project.json"}};
  }
  std::optional<std::string> fetched_remote_oid_hex(const std::string& name) override {
    last_name = name;
    last_thread = std::this_thread::get_id();
    return "fetched";
  }
  std::optional<std::string> read_blob_at(
      const std::string& commit_oid_hex,
      const std::filesystem::path& relative_path
  ) override {
    last_local_oid = commit_oid_hex;
    last_path = relative_path;
    last_thread = std::this_thread::get_id();
    return "unmerged local content";
  }
  std::optional<std::string> read_blob(const std::string& oid_hex) override {
    last_local_oid = oid_hex;
    last_thread = std::this_thread::get_id();
    return "a blob";
  }
  void keep_blob(const std::string& bytes) override {
    last_name = bytes;
    last_thread = std::this_thread::get_id();
  }
};

} // namespace

TEST_CASE(
    "Recording one save through the Git executor leaves later saves alone",
    "[git][executor]"
) {
  const auto root = holder::test::make_temp_dir();
  holder::core::SerialExecutor executor("git-record-test");
  holder::git::RealGitOps inner;
  holder::git::ExecutorGitOps git(inner, executor);
  auto operation = git.lock_operation(root);
  git.open_or_init(root);
  git.write_file("card.md", "First");
  git.stage_path("card.md");
  std::string first;
  {
    holder::git::GitOps::CommitRecord save(git, "Assistant plan added a card");
    git.commit("Private title");
    first = save.oid;
  }
  REQUIRE(first.size() == 40);
  holder::git::GitRepo repo;
  repo.open_or_init(root);
  REQUIRE(repo.head_oid() == first);
  git.write_file("card.md", "Second");
  git.stage_path("card.md");
  git.commit("Ordinary save");
  CHECK(repo.head_oid() != first);
  CHECK(repo.read_blob_at(first, "card.md") == "First");
  const auto history = repo.history_all(2, std::nullopt);
  REQUIRE(history.commits.size() == 2);
  CHECK(history.commits.front().message == "Ordinary save");
  CHECK(history.commits.back().message == "Assistant plan added a card");
}

TEST_CASE("ExecutorGitOps delegates all operations through SerialExecutor", "[git][executor]") {
  holder::core::SerialExecutor executor("git-executor-test");
  RecordingGitOps inner;
  holder::git::ExecutorGitOps git(inner, executor);

  git.open_or_init("/tmp/repo");
  REQUIRE(inner.opened_repo == std::filesystem::path("/tmp/repo"));

  git.write_file("cards/x.md", "hello");
  REQUIRE(inner.last_path == std::filesystem::path("cards/x.md"));

  git.stage_path("cards/x.md");
  REQUIRE(inner.last_path == std::filesystem::path("cards/x.md"));

  git.remove_path("cards/x.md");
  REQUIRE(inner.last_path == std::filesystem::path("cards/x.md"));

  git.commit("commit msg");
  REQUIRE(inner.last_message == "commit msg");

  git.set_remote("origin", "https://example.com/repo.git");
  REQUIRE(inner.last_name == "origin");
  REQUIRE(inner.last_url == "https://example.com/repo.git");

  git.remove_remote("origin");
  REQUIRE(inner.last_name == "origin");

  git.pull_remote_ff_only("origin");
  REQUIRE(inner.last_name == "origin");

  const auto probe = git.probe_remote("origin");
  REQUIRE(inner.last_name == "origin");
  REQUIRE(probe.status == holder::git::RemoteProbeStatus::Reachable);
  REQUIRE(probe.remote_has_head == true);
  const auto url_probe = git.probe_remote_url("https://example.com/other.git");
  REQUIRE(inner.last_url == "https://example.com/other.git");
  REQUIRE(url_probe.status == holder::git::RemoteProbeStatus::Reachable);
  REQUIRE(url_probe.remote_has_head);

  const auto push = git.push_branch("origin", "cards", true);
  REQUIRE(inner.last_name == "origin");
  REQUIRE(inner.last_branch == "cards");
  REQUIRE(inner.last_set_upstream == true);
  REQUIRE(push.status == holder::git::PushStatus::Pushed);

  REQUIRE(git.repo_dir() == std::filesystem::path("/tmp/repo"));
}

TEST_CASE("ExecutorGitOps stages and removes a batch in order", "[git][executor]") {
  holder::core::SerialExecutor executor("git-executor-test");
  RecordingGitOps inner;
  holder::git::ExecutorGitOps git(inner, executor);

  git.stage_paths({});
  CHECK(inner.staged_paths.empty());
  const std::vector<std::filesystem::path> paths{"cards/b.md", "cards/a.md", "cards/c.md"};
  git.stage_paths(paths);
  CHECK(inner.staged_paths == paths);
  git.remove_paths(paths);
  CHECK(inner.removed_paths == paths);
}

TEST_CASE(
    "ExecutorGitOps reconciles divergence and reads the preserved version",
    "[git][executor]"
) {
  holder::core::SerialExecutor executor("git-executor-test");
  RecordingGitOps inner;
  holder::git::ExecutorGitOps git(inner, executor);
  const auto worker = executor.call([] {
    return std::this_thread::get_id();
  });

  const auto merge = git.merge_remote_taking_theirs_for_conflicts("origin", "local", "remote");
  CHECK(inner.last_name == "origin");
  CHECK(inner.last_local_oid == "local");
  CHECK(inner.last_remote_oid == "remote");
  CHECK(inner.last_thread == worker);
  REQUIRE(merge.conflicted_paths.size() == 1);

  inner.last_thread = {};
  const auto unrelated =
      git.merge_unrelated_remote_taking_theirs("origin", "recovered", "remote-history");
  CHECK(inner.last_local_oid == "recovered");
  CHECK(inner.last_remote_oid == "remote-history");
  CHECK(inner.last_thread == worker);
  CHECK(unrelated.conflicted_paths == std::vector<std::string>{"project.json"});

  inner.last_thread = {};
  inner.last_name.clear();
  CHECK(git.fetched_remote_oid_hex("origin") == std::optional<std::string>("fetched"));
  CHECK(inner.last_name == "origin");
  CHECK(inner.last_thread == worker);

  const auto blob = git.read_blob_at("prior-local", merge.conflicted_paths.front());
  CHECK(inner.last_local_oid == "prior-local");
  CHECK(inner.last_path == std::filesystem::path("cards/x.md"));
  CHECK(inner.last_thread == worker);
  CHECK(blob == "unmerged local content");

  inner.last_thread = {};
  CHECK(git.read_blob("some-blob") == "a blob");
  CHECK(inner.last_local_oid == "some-blob");
  CHECK(inner.last_thread == worker);
  inner.last_thread = {};
  git.keep_blob("replaced");
  CHECK(inner.last_name == "replaced");
  CHECK(inner.last_thread == worker);
}

TEST_CASE("GitOps defaults leave credentials alone and report unsupported URL probes", "[git]") {
  RecordingGitOps git;
  holder::git::GitOps& adapter = git;
  CHECK_NOTHROW(adapter.set_credential_provider(nullptr));

  const auto result = git.GitOps::probe_remote_url("https://example.com/repo.git");
  CHECK(result.status == holder::git::RemoteProbeStatus::UnknownError);
  CHECK_FALSE(result.remote_has_head);
  CHECK(result.error_message == "URL probes are not supported by this Git adapter.");
  CHECK(git.last_url.empty());
}

TEST_CASE(
    "ExecutorGitOps keeps a push and fetch bound to the address that was checked",
    "[git][executor][remote]"
) {
  holder::core::SerialExecutor executor("git-executor-bound-test");
  const auto dir = holder::test::make_temp_dir();
  holder::test::init_bare_repo(dir / "checked");
  holder::test::init_bare_repo(dir / "replacement");
  const auto checked = (dir / "checked").string();
  const auto replacement = (dir / "replacement").string();
  holder::git::RealGitOps real;
  holder::git::ExecutorGitOps git(real, executor);
  git.open_or_init(dir / "local");
  git.write_file("seed.txt", "seed");
  git.stage_path("seed.txt");
  git.commit("Seed");
  // Changed after the sync checked it.
  git.set_remote("origin", replacement);

  REQUIRE_THROWS_AS(
      git.push_branch_to("origin", checked, "", true),
      holder::git::RemoteChangedError
  );
  REQUIRE_THROWS_AS(git.fetch_remote_from("origin", checked), holder::git::RemoteChangedError);
  CHECK_FALSE(holder::test::remote_has_local_head(dir / "local", dir / "replacement"));
  CHECK(git.effective_remote_url("origin") == replacement);
  CHECK(
      git.push_branch_to("origin", replacement, "", true).status == holder::git::PushStatus::Pushed
  );
  CHECK(holder::test::remote_has_local_head(dir / "local", dir / "replacement"));
}
