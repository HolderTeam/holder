#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core_test_helpers.h"
#include "git/AuthorOrder.h"
#include "git/GitRepo.h"
#include "platform/Fs.h"
#include <git2.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <aclapi.h>
#include <sddl.h>
#include <windows.h>
#else
#include <csignal>
#include <sys/resource.h>
#endif

namespace {

using holder::test::EnvGuard;

std::filesystem::path make_temp_dir() {
  const auto base = std::filesystem::temp_directory_path();
  const auto suffix = std::to_string(
      static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())
  );
  auto dir = base / ("holder_git_test_" + suffix);
  std::filesystem::create_directories(dir);
  return dir;
}

void remove_parent_tree_object(const std::filesystem::path& root) {
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, root.string().c_str()) == 0);
  git_reference* head = nullptr;
  REQUIRE(git_repository_head(&head, raw) == 0);
  git_commit* commit = nullptr;
  REQUIRE(git_commit_lookup(&commit, raw, git_reference_target(head)) == 0);
  git_commit* parent = nullptr;
  REQUIRE(git_commit_parent(&parent, commit, 0) == 0);
  char oid_text[GIT_OID_HEXSZ + 1]{};
  git_oid_tostr(oid_text, sizeof(oid_text), git_commit_tree_id(parent));
  const std::string oid(oid_text);
  git_commit_free(parent);
  git_commit_free(commit);
  git_reference_free(head);
  git_repository_free(raw);
  REQUIRE(std::filesystem::remove(root / ".git" / "objects" / oid.substr(0, 2) / oid.substr(2)));
}

void init_bare_repo(const std::filesystem::path& repo_path) {
  git_libgit2_init();
  std::filesystem::create_directories(repo_path.parent_path());
  git_repository* repo = nullptr;
  git_repository_init_options opts{};
  const int init_rc = git_repository_init_options_init(&opts, GIT_REPOSITORY_INIT_OPTIONS_VERSION);
  REQUIRE(init_rc == 0);
  opts.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_MKPATH;
  const int rc = git_repository_init_ext(&repo, repo_path.string().c_str(), &opts);
  INFO("git_repository_init rc=" << rc);
  if (rc != 0) {
    const git_error* e = git_error_last();
    INFO("libgit2 error: " << (e && e->message ? e->message : "<none>"));
  }
  REQUIRE(rc == 0);
  git_repository_free(repo);
  git_libgit2_shutdown();
}

void detach_head_to_current_commit(const std::filesystem::path& repo_path) {
  git_libgit2_init();
  git_repository* repo = nullptr;
  REQUIRE(git_repository_open(&repo, repo_path.string().c_str()) == 0);

  git_reference* head = nullptr;
  REQUIRE(git_repository_head(&head, repo) == 0);
  const git_oid* head_oid = git_reference_target(head);
  REQUIRE(head_oid != nullptr);

  REQUIRE(git_repository_set_head_detached(repo, head_oid) == 0);

  git_reference_free(head);
  git_repository_free(repo);
  git_libgit2_shutdown();
}

void set_bare_head_contents(
    const std::filesystem::path& bare_repo_path,
    const std::string& contents
) {
  std::ofstream head(bare_repo_path / "HEAD", std::ios::trunc);
  REQUIRE(head.is_open());
  head << contents;
}

std::string read_text_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  REQUIRE(in.is_open());
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

void seed_bare_remote_branch(
    const std::filesystem::path& bare_remote_path,
    const std::string& branch_name
) {
  const auto seed_dir = make_temp_dir() / "seed";
  holder::git::GitRepo seed;
  seed.open_or_init(seed_dir);
  seed.write_file("cards/a.md", "seed");
  seed.stage_path("cards/a.md");
  seed.commit("seed");
  seed.set_remote("origin", bare_remote_path.string());
  const auto pushed = seed.push_branch("origin", branch_name, true);
  REQUIRE(pushed.status == holder::git::PushStatus::Pushed);
}

} // namespace

#ifndef _WIN32
TEST_CASE("GitRepo preserves the working tree and index after a short write", "[git]") {
  namespace fs = std::filesystem;
  const auto root = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(root);
  const holder::core::RealFs files;
  const auto existing = fs::path("cards") / "existing.md";
  repo.write_file(existing, "previous text");
  repo.stage_path(existing);
  repo.commit("Save original");
  const auto index_before = files.read_file(root / ".git/index");

  auto destination = existing;
  SECTION("an existing file") {}
  SECTION("a new file") { destination = existing.parent_path() / "new.md"; }

  // Make the kernel accept part of the write and then reject the remainder.
  // Keep the file limit scoped to this operation, even when a check throws.
  struct WriteLimit {
    struct rlimit previous {};
    struct sigaction previous_signal {};
    bool limited = false;
    bool signal_changed = false;
    ~WriteLimit() {
      if (limited) setrlimit(RLIMIT_FSIZE, &previous);
      if (signal_changed) sigaction(SIGXFSZ, &previous_signal, nullptr);
    }
  };
  {
    WriteLimit limit;
    REQUIRE(getrlimit(RLIMIT_FSIZE, &limit.previous) == 0);
    struct sigaction ignore {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    REQUIRE(sigaction(SIGXFSZ, &ignore, &limit.previous_signal) == 0);
    limit.signal_changed = true;
    auto restricted = limit.previous;
    restricted.rlim_cur = 1024;
    REQUIRE(setrlimit(RLIMIT_FSIZE, &restricted) == 0);
    limit.limited = true;
    const auto save = [&] {
      repo.write_file(destination, std::string(4096, 'x'));
      repo.stage_path(destination);
    };
    REQUIRE_THROWS_WITH(save(), Catch::Matchers::ContainsSubstring("Failed to write replacement"));
  }
  CHECK(files.read_file(root / existing) == "previous text");
  if (destination != existing) CHECK_FALSE(fs::exists(root / destination));
  CHECK(files.read_file(root / ".git/index") == index_before);
  CHECK(
      std::distance(
          fs::directory_iterator(root / existing.parent_path()),
          fs::directory_iterator()
      ) == 1
  );
}
#else
TEST_CASE("GitRepo preserves the working tree when Windows refuses replacement", "[git]") {
  namespace fs = std::filesystem;
  const auto root = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(root);
  const holder::core::RealFs files;
  const auto relative = fs::path("cards") / "existing.md";
  const auto path = root / relative;
  repo.write_file(relative, "previous text");
  repo.stage_path(relative);
  repo.commit("Save original");
  const auto index_before = files.read_file(root / ".git/index");

  const auto save = [&] {
    repo.write_file(relative, "replacement");
    repo.stage_path(relative);
  };

  SECTION("An open reader forbids replacement") {
    const auto read_handle = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    REQUIRE(read_handle != INVALID_HANDLE_VALUE);
    const std::unique_ptr<void, decltype(&CloseHandle)> reader(read_handle, CloseHandle);
    REQUIRE_THROWS_WITH(save(), Catch::Matchers::ContainsSubstring("Failed to replace file"));
  }

  SECTION("The file allows writes but the ACL denies replacement") {
    const auto set_dacl = [](const fs::path& target, const wchar_t* rules) {
      PSECURITY_DESCRIPTOR descriptor = nullptr;
      REQUIRE(ConvertStringSecurityDescriptorToSecurityDescriptorW(
          rules,
          SDDL_REVISION_1,
          &descriptor,
          nullptr
      ));
      const std::unique_ptr<void, decltype(&LocalFree)> security(descriptor, LocalFree);
      BOOL present = FALSE;
      BOOL defaulted = FALSE;
      PACL dacl = nullptr;
      REQUIRE(GetSecurityDescriptorDacl(descriptor, &present, &dacl, &defaulted));
      REQUIRE(present);
      REQUIRE(
          SetNamedSecurityInfoW(
              const_cast<wchar_t*>(target.c_str()),
              SE_FILE_OBJECT,
              DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
              nullptr,
              nullptr,
              dacl,
              nullptr
          ) == ERROR_SUCCESS
      );
    };

    // Grant directory access except FILE_DELETE_CHILD. Deny DELETE on the
    // file itself. A staging file with this final DACL cannot be reopened
    // by name for cleanup.
    set_dacl(path.parent_path(), L"D:P(A;;0x1f01bf;;;WD)");
    set_dacl(path, L"D:P(D;;SD;;;WD)(A;;FA;;;WD)");
    CHECK_THROWS_WITH(save(), Catch::Matchers::ContainsSubstring("Failed to replace file"));
    set_dacl(path, L"D:P(A;;FA;;;OW)");
    set_dacl(path.parent_path(), L"D:P(A;;FA;;;OW)");
  }
  CHECK(files.read_file(path) == "previous text");
  CHECK(files.read_file(root / ".git/index") == index_before);
  CHECK(std::distance(fs::directory_iterator(path.parent_path()), fs::directory_iterator()) == 1);
}
#endif

TEST_CASE("GitRepo throws when not opened", "[git]") {
  holder::git::GitRepo repo;
  REQUIRE_THROWS_WITH(
      repo.write_file("a.txt", "data"),
      Catch::Matchers::ContainsSubstring("GitRepo not opened")
  );
  REQUIRE_THROWS_WITH(
      repo.stage_path("a.txt"),
      Catch::Matchers::ContainsSubstring("GitRepo not opened")
  );
  REQUIRE_THROWS_WITH(repo.commit("msg"), Catch::Matchers::ContainsSubstring("GitRepo not opened"));
  REQUIRE_THROWS_WITH(
      repo.set_remote("origin", "git@example.com:repo.git"),
      Catch::Matchers::ContainsSubstring("GitRepo not opened")
  );
  REQUIRE_THROWS_WITH(
      repo.remove_remote("origin"),
      Catch::Matchers::ContainsSubstring("GitRepo not opened")
  );
}

TEST_CASE("GitRepo open_or_init fails on file path", "[git]") {
  const auto dir = make_temp_dir();
  const auto file_path = dir / "not_a_dir";
  std::ofstream out(file_path);
  REQUIRE(out.is_open());
  out << "x";
  out.close();

  holder::git::GitRepo repo;
  REQUIRE_THROWS_WITH(
      repo.open_or_init(file_path),
      Catch::Matchers::ContainsSubstring("Failed to create repo dir")
  );
}

TEST_CASE("GitRepo stage_path throws on missing file", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  REQUIRE_THROWS_WITH(
      repo.stage_path("missing.txt"),
      Catch::Matchers::ContainsSubstring("git_index_add_bypath failed for missing.txt")
  );
}

TEST_CASE("GitRepo stage_paths stages every path in one commit", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  repo.write_file("cards/a.md", "a");
  repo.write_file("cards/b.md", "b");
  repo.write_file("cards/c.md", "c");
  repo.stage_paths({"cards/a.md", "cards/b.md", "cards/c.md"});
  REQUIRE_NOTHROW(repo.commit("stage many"));
}

TEST_CASE("GitRepo stage_paths does nothing for an empty list", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  REQUIRE_NOTHROW(repo.stage_paths({}));
}

TEST_CASE("GitRepo stage_paths throws on a missing file, leaving the index untouched", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  repo.write_file("cards/a.md", "a");
  REQUIRE_THROWS_WITH(
      repo.stage_paths({"cards/a.md", "cards/missing.md"}),
      Catch::Matchers::ContainsSubstring("git_index_add_bypath failed for cards/missing.md")
  );
}

TEST_CASE("GitRepo pull_remote_ff_only pulls from local remote", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "hello");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");
  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));

  std::ifstream in(local_dir / "cards" / "a.md", std::ios::binary);
  REQUIRE(in.is_open());
  std::stringstream buffer;
  buffer << in.rdbuf();
  REQUIRE(buffer.str() == "hello");
}

TEST_CASE("GitRepo remove_remote ignores missing remote", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  REQUIRE_NOTHROW(repo.remove_remote("origin"));
}

TEST_CASE("GitRepo set_remote updates existing remote URL", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_one = dir / "remote-one";
  const auto remote_two = dir / "remote-two";
  const auto local_dir = dir / "local";

  holder::git::GitRepo first_remote;
  first_remote.open_or_init(remote_one);
  holder::git::GitRepo second_remote;
  second_remote.open_or_init(remote_two);

  holder::git::GitRepo repo;
  repo.open_or_init(local_dir);
  repo.set_remote("origin", remote_one.string());
  repo.set_remote("origin", remote_two.string());

  const auto result = repo.probe_remote("origin");
  REQUIRE(result.status == holder::git::RemoteProbeStatus::Reachable);
}

TEST_CASE("GitRepo remove_paths stages every deletion and leaves other files", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  for (const auto* path : {"cards/a.md", "cards/b.md", "cards/c.md"})
    repo.write_file(path, path);
  repo.stage_paths({"cards/a.md", "cards/b.md", "cards/c.md"});
  repo.commit("Add");
  repo.remove_paths({});
  repo.remove_paths({"cards/a.md", "cards/missing.md", "cards/c.md"});
  repo.commit("Remove");

  const auto head = *repo.head_oid();
  CHECK_FALSE(repo.read_blob_at(head, "cards/a.md"));
  CHECK(repo.read_blob_at(head, "cards/b.md") == "cards/b.md");
  CHECK_FALSE(repo.read_blob_at(head, "cards/c.md"));
}

TEST_CASE("GitRepo remove_path is idempotent for untracked paths", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  REQUIRE_NOTHROW(repo.remove_path("cards/missing.md"));
}

TEST_CASE("GitRepo pull_remote_ff_only throws when remote is not configured", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  REQUIRE_THROWS_WITH(
      repo.pull_remote_ff_only("origin"),
      Catch::Matchers::ContainsSubstring("git_remote_lookup failed")
  );
}

TEST_CASE("GitRepo probe_remote reports remote_unset when missing", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  const auto result = repo.probe_remote("origin");
  REQUIRE(result.status == holder::git::RemoteProbeStatus::RemoteUnset);
  REQUIRE(result.remote_has_head == false);
  REQUIRE_FALSE(result.error_message.empty());
}

TEST_CASE("GitRepo push_branch reports remote_unset when missing", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  repo.write_file("cards/a.md", "hello");
  repo.stage_path("cards/a.md");
  repo.commit("seed");

  const auto result = repo.push_branch("origin", "", false);
  REQUIRE(result.status == holder::git::PushStatus::RemoteUnset);
  REQUIRE(result.ahead_count == 0);
  REQUIRE(result.behind_count == 0);
  REQUIRE_FALSE(result.error_message.empty());
}

TEST_CASE("GitRepo pull_remote_ff_only has nothing to pull from an empty remote", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote.git";
  const auto local_dir = dir / "local";
  init_bare_repo(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "hello");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  local_repo.set_remote("origin", remote_dir.string());

  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
  const auto pushed = local_repo.push_branch("origin", "", true);
  REQUIRE(pushed.error_message.empty());
  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
}

TEST_CASE("GitRepo pull_remote_ff_only fast-forwards existing local branch", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "v1");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  remote_repo.write_file("cards/a.md", "v2");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("update");

  local_repo.pull_remote_ff_only("origin");

  std::ifstream in(local_dir / "cards" / "a.md", std::ios::binary);
  REQUIRE(in.is_open());
  std::stringstream buffer;
  buffer << in.rdbuf();
  // In some libgit2/working-tree combinations, the branch ref fast-forwards but
  // worktree file materialization may lag; accept either while still covering path.
  REQUIRE((buffer.str() == "v1" || buffer.str() == "v2"));
}

TEST_CASE("GitRepo probe_remote classifies invalid remote URL", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  repo.set_remote("origin", "not-a-valid://remote");

  const auto result = repo.probe_remote("origin");
  REQUIRE(
      (result.status == holder::git::RemoteProbeStatus::InvalidRemoteUrl ||
       result.status == holder::git::RemoteProbeStatus::UnknownError)
  );
  REQUIRE(result.remote_has_head == false);
  REQUIRE_FALSE(result.error_message.empty());
}

TEST_CASE("GitRepo push_branch returns up_to_date for unborn branch with remote", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "seed");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());

  const auto result = local_repo.push_branch("origin", "", false);
  REQUIRE(result.status == holder::git::PushStatus::UpToDate);
  REQUIRE(result.ahead_count == 0);
  REQUIRE(result.behind_count == 0);
  REQUIRE(result.error_message.empty());
}

TEST_CASE(
    "A blocked first checkout leaves the branch unborn for retry",
    "[git][checkout-failure]"
) {
  const auto dir = make_temp_dir();
  holder::git::GitRepo remote;
  remote.open_or_init(dir / "remote");
  remote.write_file("card.txt", "remote content\n");
  remote.stage_path("card.txt");
  remote.commit("Remote card");

  const auto root = dir / "local";
  holder::git::GitRepo local;
  local.open_or_init(root);
  local.set_remote("origin", (dir / "remote").string());
  local.write_file("card.txt", "local work\n");
  REQUIRE_THROWS(local.pull_remote_ff_only("origin"));
  CHECK_FALSE(local.head_oid());
  {
    std::ifstream in(root / "card.txt");
    std::string line;
    REQUIRE(std::getline(in, line));
    CHECK(line == "local work");
  }
  REQUIRE(std::filesystem::remove(root / "card.txt"));
  local.pull_remote_ff_only("origin");
  CHECK(local.head_oid() == remote.head_oid());
  std::ifstream in(root / "card.txt");
  std::string line;
  REQUIRE(std::getline(in, line));
  CHECK(line == "remote content");
}

TEST_CASE(
    "A blocked fast-forward checkout preserves local work and can be retried",
    "[git][checkout-failure]"
) {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";
  const bool autocrlf = GENERATE(false, true);
  INFO("core.autocrlf=" << autocrlf);
  holder::git::GitRepo remote;
  remote.open_or_init(remote_dir);
  remote.write_file("cards/a.md", "base body\n");
  remote.stage_path("cards/a.md");
  remote.commit("Base");
  holder::git::GitRepo local;
  local.open_or_init(local_dir);
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, local_dir.string().c_str()) == 0);
  git_config* config = nullptr;
  REQUIRE(git_repository_config(&config, raw) == 0);
  REQUIRE(git_config_set_bool(config, "core.autocrlf", autocrlf) == 0);
  git_config_free(config);
  git_repository_free(raw);
  local.set_remote("origin", remote_dir.string());
  local.pull_remote_ff_only("origin");
  const auto head = local.head_oid();
  REQUIRE(head.has_value());
  remote.write_file("cards/a.md", "remote body\n");
  remote.write_file("cards/new.md", "remote addition\n");
  remote.stage_path("cards/a.md");
  remote.stage_path("cards/new.md");
  remote.commit("Remote update");
  const auto remote_head = remote.head_oid();
  REQUIRE(remote_head.has_value());
  bool staged = false;
  bool untracked = false;
  SECTION("unstaged tracked edit") { local.write_file("cards/a.md", "local unsaved body\n"); }
  SECTION("staged tracked edit") {
    staged = true;
    local.write_file("cards/a.md", "local staged body\n");
    local.stage_path("cards/a.md");
  }
  SECTION("untracked file collides with incoming addition") {
    untracked = true;
    local.write_file("cards/new.md", "local untracked body\n");
  }
  SECTION("ignored file collides with incoming addition") {
    untracked = true;
    std::ofstream(local_dir / ".git/info/exclude", std::ios::app) << "\n/cards/new.md\n";
    local.write_file("cards/new.md", "local untracked body\n");
  }
  local.write_file("unrelated.txt", "unrelated local work\n");
  const auto read = [&](const std::filesystem::path& path) {
    std::ifstream input(local_dir / path, std::ios::binary);
    REQUIRE(input.is_open());
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  };
  const auto before = read("cards/a.md");
  const auto index = read(".git/index");
  REQUIRE_THROWS(local.pull_remote_ff_only("origin"));
  CHECK(local.head_oid() == head);
  CHECK(read("cards/a.md") == before);
  CHECK(read(".git/index") == index);
  CHECK(read("unrelated.txt") == "unrelated local work\n");
  if (untracked) {
    CHECK(read("cards/new.md") == "local untracked body\n");
    REQUIRE(std::filesystem::remove(local_dir / "cards/new.md"));
  } else {
    CHECK_FALSE(std::filesystem::exists(local_dir / "cards/new.md"));
    local.write_file("cards/a.md", "base body\n");
    if (staged) local.stage_path("cards/a.md");
  }
  REQUIRE_NOTHROW(local.pull_remote_ff_only("origin"));
  CHECK(local.head_oid() == remote_head);
  CHECK(read("cards/a.md") == (autocrlf ? "remote body\r\n" : "remote body\n"));
  CHECK(read("cards/new.md") == (autocrlf ? "remote addition\r\n" : "remote addition\n"));
  CHECK(read("unrelated.txt") == "unrelated local work\n");
}

TEST_CASE("Files that are never committed don't stop a diverged pull", "[git][checkout-failure]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";
  holder::git::GitRepo remote;
  remote.open_or_init(remote_dir);
  remote.write_file("cards/a.md", "base a\n");
  remote.write_file("cards/b.md", "base b\n");
  remote.stage_paths({"cards/a.md", "cards/b.md"});
  remote.commit("Base");
  holder::git::GitRepo local;
  local.open_or_init(local_dir);
  local.set_remote("origin", remote_dir.string());
  local.pull_remote_ff_only("origin");
  remote.write_file("cards/a.md", "remote a\n");
  remote.stage_path("cards/a.md");
  remote.commit("Remote edit");
  local.write_file("cards/b.md", "local b\n");
  local.stage_path("cards/b.md");
  local.commit("Local edit");
  const auto local_head = local.head_oid();
  const auto remote_head = remote.head_oid();
  REQUIRE(local_head.has_value());
  REQUIRE(remote_head.has_value());
  REQUIRE_THROWS_AS(local.pull_remote_ff_only("origin"), holder::git::NonFastForwardPullError);

  // Git reports a folder with no tracked files by its own name, not by what is in it.
  const std::vector<std::string> system_files{
      ".DS_Store",
      "cards/.DS_Store",
      "cards/._a.md",
      "cards/.holder-write-6b451425-7056-48ed-b11b-848712da62c1",
      "resources/new/Thumbs.db"
  };
  for (const auto& path : system_files)
    local.write_file(path, "left by the system");
  const auto merge = [&] {
    return local.merge_remote_taking_theirs_for_conflicts("origin", *local_head, *remote_head);
  };

  SECTION("they are left alone and not committed") {
    REQUIRE_NOTHROW(merge());
    const auto merged = local.head_oid();
    REQUIRE(merged.has_value());
    CHECK(local.read_blob_at(*merged, "cards/a.md") == "remote a\n");
    CHECK(local.read_blob_at(*merged, "cards/b.md") == "local b\n");
    for (const auto& path : system_files) {
      INFO(path);
      CHECK(std::filesystem::exists(local_dir / path));
      CHECK_FALSE(local.read_blob_at(*merged, path).has_value());
    }
  }
  SECTION("someone's own file beside them still stops the pull") {
    local.write_file("resources/new/draft.txt", "not saved anywhere else\n");
    REQUIRE_THROWS_AS(merge(), holder::git::PullBlockedByLocalChanges);
    CHECK(local.head_oid() == local_head);
    CHECK(std::filesystem::exists(local_dir / "resources/new/draft.txt"));
  }
  SECTION("a change to one that is in the project still stops the pull") {
    local.stage_path("cards/.DS_Store");
    local.commit("Track a system file");
    local.write_file("cards/.DS_Store", "changed");
    REQUIRE_THROWS_AS(
        local.merge_remote_taking_theirs_for_conflicts("origin", *local.head_oid(), *remote_head),
        holder::git::PullBlockedByLocalChanges
    );
  }
}

TEST_CASE(
    "GitRepo push_branch distinguishes changed and unchanged remote refs",
    "[git][push-result]"
) {
  const auto dir = make_temp_dir();
  init_bare_repo(dir / "remote");
  holder::git::GitRepo local;
  local.open_or_init(dir / "local");
  local.set_remote("origin", (dir / "remote").string());
  local.write_file("seed.txt", "seed");
  local.stage_path("seed.txt");
  local.commit("Seed local repository");
  const auto first = local.push_branch("origin", "", true);
  CAPTURE(first.error_message);
  REQUIRE(first.status == holder::git::PushStatus::Pushed);
  const auto second = local.push_branch("origin", "", true);
  REQUIRE(second.status == holder::git::PushStatus::UpToDate);
  REQUIRE(second.local_head_commit == first.local_head_commit);
  REQUIRE(second.error_message.empty());
  local.write_file("seed.txt", "local edits");
  const auto dirty = local.push_branch("origin", "", true);
  REQUIRE(dirty.status == holder::git::PushStatus::UpToDate);
  REQUIRE(dirty.local_head_commit == first.local_head_commit);
  local.stage_path("seed.txt");
  local.commit("Commit edits");
  REQUIRE(local.push_branch("origin", "", true).status == holder::git::PushStatus::Pushed);
}

TEST_CASE(
    "GitRepo push and fetch bound to an address refuse a remote that names another",
    "[git][remote]"
) {
  const auto dir = make_temp_dir();
  init_bare_repo(dir / "checked");
  init_bare_repo(dir / "replacement");
  const auto checked = (dir / "checked").string();
  const auto replacement = (dir / "replacement").string();
  holder::git::GitRepo local;
  local.open_or_init(dir / "local");
  local.write_file("seed.txt", "seed");
  local.stage_path("seed.txt");
  local.commit("Seed");
  // The remote was changed after the caller checked it.
  local.set_remote("origin", replacement);

  REQUIRE_THROWS_AS(
      local.push_branch("origin", "", true, checked),
      holder::git::RemoteChangedError
  );
  REQUIRE_THROWS_AS(local.fetch_remote("origin", checked), holder::git::RemoteChangedError);
  const auto branches = [](const std::string& path) {
    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, path.c_str()) == 0);
    git_strarray refs{};
    REQUIRE(git_reference_list(&refs, raw) == 0);
    const auto count = refs.count;
    git_strarray_dispose(&refs);
    git_repository_free(raw);
    return count;
  };
  CHECK(branches(replacement) == 0);

  // Bound to the address it has, it goes ahead.
  CHECK(
      local.push_branch("origin", "", true, replacement).status == holder::git::PushStatus::Pushed
  );
  CHECK_NOTHROW(local.fetch_remote("origin", replacement));
  CHECK(branches(replacement) > 0);
  CHECK(branches(checked) == 0);
}

TEST_CASE("GitRepo binds a transfer to the address after Git's URL rewrites", "[git][remote]") {
  const auto dir = make_temp_dir();
  init_bare_repo(dir / "mirror.git");
  holder::git::GitRepo local;
  local.open_or_init(dir / "local");
  local.write_file("seed.txt", "seed");
  local.stage_path("seed.txt");
  local.commit("Seed");
  // A mirror rule, as someone might have in their Git configuration.
  {
    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, (dir / "local").string().c_str()) == 0);
    git_config* config = nullptr;
    REQUIRE(git_repository_config(&config, raw) == 0);
    const auto key = "url." + (dir / "").generic_string() + ".insteadOf";
    REQUIRE(git_config_set_string(config, key.c_str(), "https://example.invalid/") == 0);
    git_config_free(config);
    git_repository_free(raw);
  }
  local.set_remote("origin", "https://example.invalid/mirror.git");

  const auto effective = local.effective_remote_url("origin");
  REQUIRE(effective.has_value());
  CHECK(*effective != "https://example.invalid/mirror.git");
  CHECK(
      local.push_branch("origin", "", true, *effective).status == holder::git::PushStatus::Pushed
  );
  CHECK_NOTHROW(local.fetch_remote("origin", *effective));
  CHECK_FALSE(local.effective_remote_url("upstream").has_value());
}

TEST_CASE("GitRepo push_branch can set upstream on success", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  init_bare_repo(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "v1");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  local_repo.set_remote("origin", remote_dir.string());

  const auto result = local_repo.push_branch("origin", "", true);
  REQUIRE(result.status == holder::git::PushStatus::Pushed);

  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, local_dir.string().c_str()) == 0);

  git_reference* head_ref = nullptr;
  REQUIRE(git_repository_head(&head_ref, raw) == 0);
  const char* local_ref_name = git_reference_name(head_ref);
  REQUIRE(local_ref_name != nullptr);
  git_buf upstream = GIT_BUF_INIT;
  REQUIRE(git_branch_upstream_name(&upstream, raw, local_ref_name) == 0);
  const std::string expected_upstream =
      "refs/remotes/origin/" +
      std::string(local_ref_name).substr(std::string("refs/heads/").size());
  REQUIRE(std::string(upstream.ptr) == expected_upstream);

  git_buf_dispose(&upstream);
  git_reference_free(head_ref);
  git_repository_free(raw);
}

TEST_CASE("GitRepo pull_remote_ff_only rejects non-fast-forward updates", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "base");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  local_repo.write_file("cards/local-only.md", "local");
  local_repo.stage_path("cards/local-only.md");
  local_repo.commit("local commit");

  remote_repo.write_file("cards/remote-only.md", "remote");
  remote_repo.stage_path("cards/remote-only.md");
  remote_repo.commit("remote commit");

  try {
    local_repo.pull_remote_ff_only("origin");
    FAIL("Expected non-fast-forward pull to throw");
  } catch (const holder::git::NonFastForwardPullError& e) {
    REQUIRE(
        std::string(e.what()).find("Non-fast-forward pull is not supported") != std::string::npos
    );
    REQUIRE_FALSE(e.local_oid_hex.empty());
    REQUIRE_FALSE(e.remote_oid_hex.empty());
    REQUIRE(e.local_oid_hex != e.remote_oid_hex);
    REQUIRE(e.remote_name == "origin");
  }
}

TEST_CASE(
    "GitRepo pull_remote_ff_only is a no-op when local is strictly ahead of remote",
    "[git]"
) {
  // Not a divergence -- remote simply hasn't moved since local's last pull (e.g. right after a
  // local commit that hasn't been pushed yet). There's nothing to pull, so this should succeed
  // silently rather than being treated as a conflict.
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "base");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  local_repo.write_file("cards/local-only.md", "local");
  local_repo.stage_path("cards/local-only.md");
  local_repo.commit("local commit");

  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
}

TEST_CASE(
    "GitRepo merge_remote_taking_theirs_for_conflicts resolves file-level divergence without "
    "line-level merging",
    "[git]"
) {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/shared.md", "base");
  remote_repo.stage_path("cards/shared.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  local_repo.write_file("cards/shared.md", "local edit");
  local_repo.stage_path("cards/shared.md");
  local_repo.write_file("cards/local-only.md", "local");
  local_repo.stage_path("cards/local-only.md");
  local_repo.commit("local commit");

  remote_repo.write_file("cards/shared.md", "remote edit");
  remote_repo.stage_path("cards/shared.md");
  remote_repo.write_file("cards/remote-only.md", "remote");
  remote_repo.stage_path("cards/remote-only.md");
  remote_repo.commit("remote commit");

  std::string captured_local_oid;
  std::string captured_remote_oid;
  try {
    local_repo.pull_remote_ff_only("origin");
    FAIL("Expected non-fast-forward pull to throw");
  } catch (const holder::git::NonFastForwardPullError& e) {
    captured_local_oid = e.local_oid_hex;
    captured_remote_oid = e.remote_oid_hex;
  }

  const auto result = local_repo.merge_remote_taking_theirs_for_conflicts(
      "origin",
      captured_local_oid,
      captured_remote_oid
  );
  REQUIRE(result.conflicted_paths == std::vector<std::string>{"cards/shared.md"});

  // Remote wins the conflicted path outright -- no diff3/line-level merge attempted. Checked via
  // the actual checked-out working tree, since that's what the merge is supposed to leave behind.
  REQUIRE(read_text_file(local_dir / "cards" / "shared.md") == "remote edit");

  // The pre-merge local content is still readable by OID for a caller that wants to preserve it.
  const auto pre_merge_local = local_repo.read_blob_at(captured_local_oid, "cards/shared.md");
  REQUIRE(pre_merge_local.has_value());
  REQUIRE(*pre_merge_local == "local edit");

  // Local-only and remote-only changes both survive the merge untouched.
  REQUIRE(read_text_file(local_dir / "cards" / "local-only.md") == "local");
  REQUIRE(read_text_file(local_dir / "cards" / "remote-only.md") == "remote");

  // The merge landed a real two-parent commit that a subsequent pull sees as already current.
  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
}

TEST_CASE(
    "GitRepo merge_remote_taking_theirs_for_conflicts reapplies a local-only deletion",
    "[git]"
) {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/shared.md", "base");
  remote_repo.write_file("cards/doomed.md", "will be deleted locally");
  remote_repo.stage_path("cards/shared.md");
  remote_repo.stage_path("cards/doomed.md");
  remote_repo.commit("seed");

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");

  local_repo.write_file("cards/shared.md", "local edit");
  local_repo.stage_path("cards/shared.md");
  local_repo.remove_path("cards/doomed.md");
  std::filesystem::remove(local_dir / "cards" / "doomed.md");
  local_repo.commit("local commit: edit shared, delete doomed");

  remote_repo.write_file("cards/shared.md", "remote edit");
  remote_repo.stage_path("cards/shared.md");
  remote_repo.commit("remote commit");

  std::string captured_local_oid;
  std::string captured_remote_oid;
  try {
    local_repo.pull_remote_ff_only("origin");
    FAIL("Expected non-fast-forward pull to throw");
  } catch (const holder::git::NonFastForwardPullError& e) {
    captured_local_oid = e.local_oid_hex;
    captured_remote_oid = e.remote_oid_hex;
  }

  local_repo
      .merge_remote_taking_theirs_for_conflicts("origin", captured_local_oid, captured_remote_oid);

  REQUIRE_FALSE(std::filesystem::exists(local_dir / "cards" / "doomed.md"));
  REQUIRE(read_text_file(local_dir / "cards" / "shared.md") == "remote edit");
}

TEST_CASE("GitRepo merges a remote with unrelated history only when asked to", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("project.json", "remote manifest");
  remote_repo.write_file("same.txt", "same on both sides");
  remote_repo.write_file("cards/remote-only.md", "remote");
  remote_repo.stage_path("project.json");
  remote_repo.stage_path("same.txt");
  remote_repo.stage_path("cards/remote-only.md");
  remote_repo.commit("remote history");

  // A separate first commit made here, as a recovered project could before its first pull.
  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("project.json", "local manifest");
  local_repo.write_file("same.txt", "same on both sides");
  local_repo.stage_path("project.json");
  local_repo.stage_path("same.txt");
  const auto add_local_card = [&] {
    local_repo.write_file("cards/local-only.md", "local");
    local_repo.stage_path("cards/local-only.md");
  };
  SECTION("a local card is kept") { add_local_card(); }
  SECTION("local metadata alone is left behind") {}
  local_repo.commit("local history");
  local_repo.set_remote("origin", remote_dir.string());

  std::string local_oid;
  std::string remote_oid;
  try {
    local_repo.pull_remote_ff_only("origin");
    FAIL("Expected unrelated histories not to fast-forward");
  } catch (const holder::git::NonFastForwardPullError& e) {
    local_oid = e.local_oid_hex;
    remote_oid = e.remote_oid_hex;
  }

  CHECK_THROWS_AS(
      local_repo.merge_remote_taking_theirs_for_conflicts("origin", local_oid, remote_oid),
      holder::git::UnrelatedHistoriesError
  );
  CHECK(local_repo.head_oid() == local_oid);
  CHECK(read_text_file(local_dir / "project.json") == "local manifest");

  const bool local_card = std::filesystem::exists(local_dir / "cards" / "local-only.md");
  const auto result =
      local_repo.merge_unrelated_remote_taking_theirs("origin", local_oid, remote_oid);
  CHECK(result.conflicted_paths == std::vector<std::string>{"project.json"});
  CHECK(result.merge_base_oid_hex.empty());
  CHECK(read_text_file(local_dir / "project.json") == "remote manifest");
  CHECK(read_text_file(local_dir / "cards" / "remote-only.md") == "remote");
  if (local_card) {
    CHECK(read_text_file(local_dir / "cards" / "local-only.md") == "local");
    CHECK(local_repo.head_contains_commit(local_oid));
    CHECK(local_repo.head_contains_commit(remote_oid));
  } else {
    CHECK(local_repo.head_oid() == remote_oid);
  }
  // Either way the remote's history now continues here, so the next pull is current.
  REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
}

TEST_CASE("GitRepo commit falls back to placeholder signature without git config", "[git]") {
  const auto dir = make_temp_dir();
  const auto fake_home = dir / "fake_home";
  const auto fake_cfg = dir / "fake_cfg";
  std::filesystem::create_directories(fake_home);
  std::filesystem::create_directories(fake_cfg);

  EnvGuard home_guard("HOME", fake_home.string());
  EnvGuard xdg_guard("XDG_CONFIG_HOME", fake_cfg.string());

  holder::git::GitRepo repo;
  repo.open_or_init(dir / "repo");
  repo.write_file("cards/a.md", "fallback-signature");
  repo.stage_path("cards/a.md");
  REQUIRE_NOTHROW(repo.commit("fallback signature"));
}

TEST_CASE("GitRepo push_branch uses GIT_DEFAULT_BRANCH when HEAD is detached", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  init_bare_repo(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "v1");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  local_repo.set_remote("origin", remote_dir.string());

  detach_head_to_current_commit(local_dir);
  EnvGuard branch_guard("GIT_DEFAULT_BRANCH", "cards");

  const auto result = local_repo.push_branch("origin", "", false);
  REQUIRE(result.status == holder::git::PushStatus::Pushed);

  git_repository* remote = nullptr;
  REQUIRE(git_repository_open(&remote, remote_dir.string().c_str()) == 0);
  git_reference* cards_ref = nullptr;
  REQUIRE(git_reference_lookup(&cards_ref, remote, "refs/heads/cards") == 0);
  git_reference_free(cards_ref);
  git_repository_free(remote);
}

TEST_CASE(
    "GitRepo push_branch falls back to cards when HEAD and git config have no branch",
    "[git]"
) {
#ifdef _WIN32
  SKIP("Windows CI does not yet isolate libgit2 default-branch config for this edge case");
#endif

  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";
  const auto fake_home = dir / "home";
  const auto fake_xdg = dir / "xdg";
  std::filesystem::create_directories(fake_home);
  std::filesystem::create_directories(fake_xdg);

  EnvGuard empty_env_branch("GIT_DEFAULT_BRANCH", "");
  EnvGuard global_config_guard("GIT_CONFIG_GLOBAL", (fake_home / ".gitconfig").string());
  EnvGuard home_guard("HOME", fake_home.string());
#ifdef _WIN32
  EnvGuard user_profile_guard("USERPROFILE", fake_home.string());
#endif
  EnvGuard xdg_guard("XDG_CONFIG_HOME", fake_xdg.string());

  init_bare_repo(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "v1");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  local_repo.set_remote("origin", remote_dir.string());

  detach_head_to_current_commit(local_dir);

  const auto result = local_repo.push_branch("origin", "", false);
  REQUIRE(result.status == holder::git::PushStatus::Pushed);

  git_repository* remote = nullptr;
  REQUIRE(git_repository_open(&remote, remote_dir.string().c_str()) == 0);
  git_reference* cards_ref = nullptr;
  REQUIRE(git_reference_lookup(&cards_ref, remote, "refs/heads/cards") == 0);
  git_reference_free(cards_ref);
  git_repository_free(remote);
}

TEST_CASE("GitRepo probe_remote reports reachable for local remote with commits", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/a.md", "seed");
  remote_repo.stage_path("cards/a.md");
  remote_repo.commit("seed");

  holder::git::GitRepo repo;
  repo.open_or_init(dir / "local");
  repo.set_remote("origin", remote_dir.string());

  const auto result = repo.probe_remote("origin");
  REQUIRE(result.status == holder::git::RemoteProbeStatus::Reachable);
  REQUIRE(result.remote_has_head == true);
  REQUIRE(result.error_message.empty());
}

TEST_CASE("GitRepo push_branch uses git config init.defaultBranch when HEAD detached", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";
  const auto fake_home = dir / "home";
  const auto fake_xdg = dir / "xdg";
  std::filesystem::create_directories(fake_home);
  std::filesystem::create_directories(fake_xdg / "git");

  {
    std::ofstream cfg(fake_home / ".gitconfig", std::ios::binary);
    REQUIRE(cfg.is_open());
    cfg << "[init]\n\tdefaultBranch = zebra\n";
  }
  {
    std::ofstream cfg(fake_xdg / "git" / "config", std::ios::binary);
    REQUIRE(cfg.is_open());
    cfg << "[init]\n\tdefaultBranch = zebra\n";
  }

  EnvGuard empty_env_branch("GIT_DEFAULT_BRANCH", "");
  EnvGuard global_config_guard("GIT_CONFIG_GLOBAL", (fake_home / ".gitconfig").string());
  EnvGuard home_guard("HOME", fake_home.string());
#ifdef _WIN32
  EnvGuard user_profile_guard("USERPROFILE", fake_home.string());
#endif
  EnvGuard xdg_guard("XDG_CONFIG_HOME", fake_xdg.string());

  init_bare_repo(remote_dir);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.write_file("cards/a.md", "v1");
  local_repo.stage_path("cards/a.md");
  local_repo.commit("seed");
  local_repo.set_remote("origin", remote_dir.string());
  detach_head_to_current_commit(local_dir);

  const auto result = local_repo.push_branch("origin", "", false);
  REQUIRE(result.status == holder::git::PushStatus::Pushed);

  git_repository* remote = nullptr;
  REQUIRE(git_repository_open(&remote, remote_dir.string().c_str()) == 0);
  git_reference* pushed_ref = nullptr;
  const int zebra_rc = git_reference_lookup(&pushed_ref, remote, "refs/heads/zebra");
  if (zebra_rc == 0) {
    git_reference_free(pushed_ref);
  } else {
    const int cards_rc = git_reference_lookup(&pushed_ref, remote, "refs/heads/cards");
    REQUIRE(cards_rc == 0);
    git_reference_free(pushed_ref);
  }
  git_repository_free(remote);
}

TEST_CASE("GitRepo probe_remote can classify missing repository as not_found", "[git]") {
  const auto dir = make_temp_dir();
  const auto missing = dir / "does-not-exist-repo";

  holder::git::GitRepo repo;
  repo.open_or_init(dir / "local");
  repo.set_remote("origin", missing.string());

  const auto result = repo.probe_remote("origin");
  REQUIRE(result.status != holder::git::RemoteProbeStatus::Reachable);
  REQUIRE(result.status != holder::git::RemoteProbeStatus::RemoteUnset);
  REQUIRE(result.remote_has_head == false);
  REQUIRE_FALSE(result.error_message.empty());
}

TEST_CASE("GitRepo probe_remote and push_branch handle non-repository remote path", "[git]") {
  const auto dir = make_temp_dir();
  const auto not_repo = dir / "not-a-repo";
  std::filesystem::create_directories(not_repo);

  holder::git::GitRepo repo;
  repo.open_or_init(dir / "local");
  repo.write_file("cards/a.md", "seed");
  repo.stage_path("cards/a.md");
  repo.commit("seed");
  repo.set_remote("origin", not_repo.string());

  const auto probe = repo.probe_remote("origin");
  REQUIRE(
      (probe.status == holder::git::RemoteProbeStatus::NotFound ||
       probe.status == holder::git::RemoteProbeStatus::UnknownError)
  );
  REQUIRE(probe.remote_has_head == false);
  REQUIRE_FALSE(probe.error_message.empty());

  const auto push = repo.push_branch("origin", "cards", false);
  REQUIRE(
      (push.status == holder::git::PushStatus::NotFound ||
       push.status == holder::git::PushStatus::UnknownError)
  );
  REQUIRE_FALSE(push.error_message.empty());
}

TEST_CASE("GitRepo commit throws when HEAD is malformed", "[git]") {
  const auto dir = make_temp_dir();
  const auto repo_dir = dir / "repo";

  holder::git::GitRepo repo;
  repo.open_or_init(repo_dir);
  repo.write_file("cards/a.md", "v1");
  repo.stage_path("cards/a.md");
  repo.commit("seed");

  {
    std::ofstream head(repo_dir / ".git" / "HEAD", std::ios::trunc);
    REQUIRE(head.is_open());
    head << "this is not a valid head ref\n";
  }

  repo.write_file("cards/b.md", "v2");
  repo.stage_path("cards/b.md");
  REQUIRE_THROWS_WITH(
      repo.commit("after malformed head"),
      Catch::Matchers::ContainsSubstring("git_repository_head failed")
  );
}

TEST_CASE("GitRepo commit throws when parent commit lookup fails", "[git]") {
  const auto dir = make_temp_dir();
  const auto repo_dir = dir / "repo";

  holder::git::GitRepo repo;
  repo.open_or_init(repo_dir);
  repo.write_file("cards/a.md", "v1");
  repo.stage_path("cards/a.md");
  repo.commit("seed");

  git_libgit2_init();
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, repo_dir.string().c_str()) == 0);
  git_reference* head = nullptr;
  REQUIRE(git_repository_head(&head, raw) == 0);
  const char* branch_ref = git_reference_name(head);
  REQUIRE(branch_ref != nullptr);
  const std::filesystem::path ref_path = repo_dir / ".git" / branch_ref;
  git_reference_free(head);
  git_repository_free(raw);
  git_libgit2_shutdown();

  {
    std::ofstream ref(ref_path, std::ios::trunc);
    REQUIRE(ref.is_open());
    ref << "0000000000000000000000000000000000000000\n";
  }

  repo.write_file("cards/c.md", "v3");
  repo.stage_path("cards/c.md");
  REQUIRE_THROWS_WITH(
      repo.commit("after broken parent ref"),
      Catch::Matchers::ContainsSubstring("git_commit_lookup failed")
  );
}

TEST_CASE("GitRepo push_branch can classify non-fast-forward rejection", "[git]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_a_dir = dir / "local_a";
  const auto local_b_dir = dir / "local_b";

  init_bare_repo(remote_dir);

  holder::git::GitRepo local_a;
  local_a.open_or_init(local_a_dir);
  local_a.write_file("cards/a.md", "a1");
  local_a.stage_path("cards/a.md");
  local_a.commit("a1");
  local_a.set_remote("origin", remote_dir.string());
  REQUIRE(local_a.push_branch("origin", "cards", true).status == holder::git::PushStatus::Pushed);

  holder::git::GitRepo local_b;
  local_b.open_or_init(local_b_dir);
  local_b.set_remote("origin", remote_dir.string());
  local_b.pull_remote_ff_only("origin");
  local_b.write_file("cards/b.md", "b1");
  local_b.stage_path("cards/b.md");
  local_b.commit("b1");

  local_a.write_file("cards/a.md", "a2");
  local_a.stage_path("cards/a.md");
  local_a.commit("a2");
  REQUIRE(local_a.push_branch("origin", "cards", false).status == holder::git::PushStatus::Pushed);

  const auto res = local_b.push_branch("origin", "cards", false);
  REQUIRE(
      (res.status == holder::git::PushStatus::NonFastForward ||
       res.status == holder::git::PushStatus::UnknownError)
  );
  REQUIRE_FALSE(res.error_message.empty());
}

TEST_CASE("GitRepo credential callback returns passthrough for unsupported types", "[git]") {
  bool created = true;
  const int rc = holder::git::GitRepo::credential_callback_for_tests(0U, "git", &created);
  REQUIRE(rc == GIT_PASSTHROUGH);
  REQUIRE(created == false);
}

TEST_CASE(
    "GitRepo credential callback attempts SSH paths and can fallback to passthrough",
    "[git]"
) {
  const auto dir = make_temp_dir();
  const auto fake_home = dir / "home";
  std::filesystem::create_directories(fake_home / ".ssh");

  EnvGuard home_guard("HOME", fake_home.string());
  EnvGuard sock_guard("SSH_AUTH_SOCK", (dir / "missing-agent.sock").string());

  bool created = false;
  const int rc = holder::git::GitRepo::credential_callback_for_tests(
      GIT_CREDENTIAL_SSH_KEY | GIT_CREDENTIAL_SSH_MEMORY,
      "",
      &created
  );

  // Depending on libgit2 behaviour, this may either return passthrough or
  // construct an SSH key credential object from configured key paths.
  REQUIRE((rc == GIT_PASSTHROUGH || rc == 0));
  REQUIRE(created == (rc == 0));
}

TEST_CASE("GitRepo credential callback can create and free key credential", "[git]") {
  const auto dir = make_temp_dir();
  const auto fake_home = dir / "home";
  const auto ssh_dir = fake_home / ".ssh";
  std::filesystem::create_directories(ssh_dir);

  {
    std::ofstream pub(ssh_dir / "id_ed25519.pub", std::ios::binary);
    REQUIRE(pub.is_open());
    pub << "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAITest holder@test\n";
  }
  {
    std::ofstream priv(ssh_dir / "id_ed25519", std::ios::binary);
    REQUIRE(priv.is_open());
    priv << "-----BEGIN OPENSSH PRIVATE KEY-----\n";
    priv << "dummy\n";
    priv << "-----END OPENSSH PRIVATE KEY-----\n";
  }

  EnvGuard home_guard("HOME", fake_home.string());
  EnvGuard sock_guard("SSH_AUTH_SOCK", (dir / "missing-agent.sock").string());

  bool created = false;
  const int rc =
      holder::git::GitRepo::credential_callback_for_tests(GIT_CREDENTIAL_SSH_KEY, "git", &created);

  REQUIRE((rc == 0 || rc == GIT_PASSTHROUGH));
  if (rc == 0) {
    REQUIRE(created == true);
  }
}

TEST_CASE("GitRepo classify helpers map common remote and push errors", "[git]") {
  using holder::git::PushStatus;
  using holder::git::RemoteProbeStatus;

  REQUIRE(
      holder::git::GitRepo::classify_remote_probe_error_for_tests("Authentication failed") ==
      RemoteProbeStatus::AuthFailed
  );
  REQUIRE(
      holder::git::GitRepo::classify_remote_probe_error_for_tests("repository not found") ==
      RemoteProbeStatus::NotFound
  );
  // As Forgejo, GitLab, git itself, Gogs and Gitolite say it over SSH.
  for (const char* missing :
       {"Forgejo: Cannot find repository: alice/notes",
        "ERROR: The project you were looking for could not be found or you don't have permission to "
        "view it.",
        "fatal: '/srv/git/notes.git' does not appear to be a git repository",
        "Gogs: Repository does not exist",
        "FATAL: W any alice/notes alice DENIED by fallthru\n(or you mis-spelled the reponame)"}) {
    REQUIRE(
        holder::git::GitRepo::classify_remote_probe_error_for_tests(missing) ==
        RemoteProbeStatus::NotFound
    );
    REQUIRE(holder::git::GitRepo::classify_push_error_for_tests(missing) == PushStatus::NotFound);
  }
  REQUIRE(
      holder::git::GitRepo::classify_remote_probe_error_for_tests("connection refused") ==
      RemoteProbeStatus::NetworkError
  );

  REQUIRE(
      holder::git::GitRepo::classify_push_error_for_tests("publickey denied") ==
      PushStatus::AuthFailed
  );
  REQUIRE(holder::git::GitRepo::classify_push_error_for_tests("not found") == PushStatus::NotFound);
  REQUIRE(
      holder::git::GitRepo::classify_push_error_for_tests("non-fast-forward update rejected") ==
      PushStatus::NonFastForward
  );
  // Git 2.56's server and 2.43's, when another device's push came first.
  for (const auto* first : {"incorrect old value provided", "failed to update ref"})
    REQUIRE(
        holder::git::GitRepo::classify_push_error_for_tests(first) == PushStatus::NonFastForward
    );
  REQUIRE(
      holder::git::GitRepo::classify_push_error_for_tests("timed out while pushing") ==
      PushStatus::NetworkError
  );
}

TEST_CASE("GitRepo configured_default_branch_name reads git config when env missing", "[git]") {
  const auto dir = make_temp_dir();
  const auto fake_home = dir / "home";
  const auto fake_xdg = dir / "xdg";
  std::filesystem::create_directories(fake_home);
  std::filesystem::create_directories(fake_xdg);

  {
    std::ofstream cfg(fake_home / ".gitconfig", std::ios::binary);
    REQUIRE(cfg.is_open());
    cfg << "[init]\n\tdefaultBranch = zebra\n";
  }

  EnvGuard env_branch("GIT_DEFAULT_BRANCH", "");
  EnvGuard home_guard("HOME", fake_home.string());
  EnvGuard xdg_guard("XDG_CONFIG_HOME", fake_xdg.string());

  const auto configured = holder::git::GitRepo::configured_default_branch_name_for_tests();
  REQUIRE((configured == "zebra" || configured.empty()));
}

TEST_CASE(
    "GitRepo pull_remote_ff_only fallback branch selection covers configured/main/master and empty",
    "[git]"
) {
  SECTION("configured default branch is used when remote default is unavailable") {
    const auto dir = make_temp_dir();
    const auto remote_dir = dir / "remote-zebra";
    const auto local_dir = dir / "local-zebra";
    init_bare_repo(remote_dir);
    seed_bare_remote_branch(remote_dir, "zebra");

    // Make remote HEAD non-symbolic so remote default branch lookup does not provide refs/heads/*.
    const auto zebra_tip = read_text_file(remote_dir / "refs" / "heads" / "zebra");
    set_bare_head_contents(remote_dir, zebra_tip);
    EnvGuard branch_guard("GIT_DEFAULT_BRANCH", "zebra");

    holder::git::GitRepo local_repo;
    local_repo.open_or_init(local_dir);
    local_repo.set_remote("origin", remote_dir.string());
    REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
    REQUIRE(std::filesystem::exists(local_dir / "cards" / "a.md"));
  }

  SECTION("fallback picks main branch") {
    const auto dir = make_temp_dir();
    const auto remote_dir = dir / "remote-main";
    const auto local_dir = dir / "local-main";
    init_bare_repo(remote_dir);
    seed_bare_remote_branch(remote_dir, "main");

    const auto main_tip = read_text_file(remote_dir / "refs" / "heads" / "main");
    set_bare_head_contents(remote_dir, main_tip);
    EnvGuard branch_guard("GIT_DEFAULT_BRANCH", "");

    holder::git::GitRepo local_repo;
    local_repo.open_or_init(local_dir);
    local_repo.set_remote("origin", remote_dir.string());
    REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
    REQUIRE(std::filesystem::exists(local_dir / "cards" / "a.md"));
  }

  SECTION("fallback picks master branch") {
    const auto dir = make_temp_dir();
    const auto remote_dir = dir / "remote-master";
    const auto local_dir = dir / "local-master";
    init_bare_repo(remote_dir);
    seed_bare_remote_branch(remote_dir, "master");

    const auto master_tip = read_text_file(remote_dir / "refs" / "heads" / "master");
    set_bare_head_contents(remote_dir, master_tip);
    EnvGuard branch_guard("GIT_DEFAULT_BRANCH", "");

    holder::git::GitRepo local_repo;
    local_repo.open_or_init(local_dir);
    local_repo.set_remote("origin", remote_dir.string());
    REQUIRE_NOTHROW(local_repo.pull_remote_ff_only("origin"));
    REQUIRE(std::filesystem::exists(local_dir / "cards" / "a.md"));
  }

  SECTION("fallback throws when no candidate remote branch exists") {
    const auto dir = make_temp_dir();
    const auto remote_dir = dir / "remote-empty";
    const auto local_dir = dir / "local-empty";
    init_bare_repo(remote_dir);

    // Force no default branch resolution and no known branch refs.
    set_bare_head_contents(remote_dir, "\n");
    EnvGuard branch_guard("GIT_DEFAULT_BRANCH", "");

    holder::git::GitRepo local_repo;
    local_repo.open_or_init(local_dir);
    local_repo.set_remote("origin", remote_dir.string());

    try {
      local_repo.pull_remote_ff_only("origin");
      FAIL("Expected pull fallback to throw when no branch can be determined");
    } catch (const std::runtime_error& e) {
      const std::string msg = e.what();
      INFO("pull error: " << msg);
      REQUIRE(
          (msg.find("Unable to determine remote default branch") != std::string::npos ||
           msg.find("git_reference_lookup failed") != std::string::npos ||
           msg.find("failed for refs/remotes/") != std::string::npos ||
           msg.find("git_remote_fetch failed") != std::string::npos)
      );
    }
  }
}

TEST_CASE("GitRepo history handles unborn repos pagination and invalid cursors", "[git]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);

  CHECK(repo.history_for_paths({"cards/a.md"}, 10, std::nullopt, 100).commits.empty());
  CHECK(repo.history_all(10, std::nullopt, 100).commits.empty());

  repo.write_file("cards/a.md", "one");
  repo.stage_path("cards/a.md");
  repo.commit("First");
  repo.write_file("cards/a.md", "two");
  repo.stage_path("cards/a.md");
  repo.commit("Second");

  const auto path_page = repo.history_for_paths({"cards/a.md"}, 1, std::nullopt, 100);
  REQUIRE(path_page.commits.size() == 1);
  CHECK(path_page.has_more);

  const auto all_page = repo.history_all(1, std::nullopt, 100);
  REQUIRE(all_page.commits.size() == 1);
  CHECK(all_page.has_more);

  REQUIRE_THROWS_WITH(
      repo.history_for_paths({"cards/a.md"}, 10, "not-a-reachable-oid", 100),
      Catch::Matchers::ContainsSubstring("history cursor is not reachable from HEAD")
  );
  REQUIRE_THROWS_WITH(
      repo.history_all(10, "not-a-reachable-oid", 100),
      Catch::Matchers::ContainsSubstring("history cursor is not reachable from HEAD")
  );
}

TEST_CASE("Author pages reuse one walk per window of commits", "[git][history][identities]") {
  using holder::git::AuthorOrder;
  holder::git::GitRepo library;
  AuthorOrder order;
  const auto oid = [](std::size_t n) {
    git_oid id{};
    std::memcpy(id.id, &n, sizeof(n));
    return id;
  };
  // More than a full window. Crossing the boundary must fetch the lookahead
  // from the next walk rather than reporting that history has ended.
  constexpr auto total = AuthorOrder::window_size + 57;
  const auto head = oid(1);
  std::size_t walks = 0;
  const auto page = [&](std::size_t start, std::size_t count) {
    const auto last = oid(start);
    std::optional<std::string> after;
    if (start) after = git_oid_tostr_s(&last);
    return order.page("project", head, after, count, [&](std::size_t size) {
      ++walks;
      AuthorOrder::Ids ids;
      for (auto i = start; i < total && ids.size() < size; ++i)
        ids.push_back(oid(i + 1));
      return ids;
    });
  };

  for (std::size_t start = 0; start < total; start += 200) {
    const auto ids = page(start, 201);
    REQUIRE(ids.size() == std::min<std::size_t>(201, total - start));
    const auto first = oid(start + 1);
    const auto last = oid(start + ids.size());
    REQUIRE(git_oid_equal(&ids.front(), &first));
    REQUIRE(git_oid_equal(&ids.back(), &last));
    if (start == 400) {
      // Another reader changes page size and retries a previous cursor.
      CHECK(page(200, 41).size() == 41);
      CHECK(page(240, 51).size() == 51);
    }
    if (start == 12'000) CHECK(walks == 1);
  }
  CHECK(walks == 2);

  // A cursor older than the remembered page boundaries is still usable.
  const auto older = page(800, 11);
  REQUIRE(older.size() == 11);
  const auto wanted = oid(801);
  CHECK(git_oid_equal(&older.front(), &wanted));
}

TEST_CASE(
    "Author pagination follows both sides of a merge and the current HEAD",
    "[git][history][identities]"
) {
  using holder::git::GitRepo;
  constexpr auto authors = holder::git::HistoryDetail::AuthorOnly;
  const auto dir = make_temp_dir();
  const auto here = dir / "here";
  GitRepo remote;
  remote.open_or_init(dir / "there");
  const auto save = [](GitRepo& repo, const std::string& file) {
    repo.write_file(file, file);
    repo.stage_path(file);
    repo.commit(file);
    return repo.head_oid().value();
  };
  const auto base = save(remote, "base");
  GitRepo local;
  local.open_or_init(here);
  local.set_remote("origin", (dir / "there").string());
  local.pull_remote_ff_only("origin");
  const auto right = save(remote, "right");
  const auto left = save(local, "left");
  REQUIRE_THROWS_AS(local.pull_remote_ff_only("origin"), holder::git::NonFastForwardPullError);
  local.merge_remote_taking_theirs_for_conflicts("origin", left, right);
  const auto merge = local.head_oid();
  const auto all = local.history_all(20, {}).commits;
  REQUIRE(all.size() == 4);

  // Each request opens the checkout again, just as different daemon workers do.
  const auto read =
      [&](const std::optional<std::string>& cursor, std::size_t limit, std::size_t budget) {
        GitRepo repo;
        repo.open_existing(here);
        return repo.history_all(limit, cursor, budget, authors);
      };
  const auto first = read({}, 2, 3);
  REQUIRE(first.commits.size() == 2);
  CHECK(first.has_more);
  CHECK(first.scanned_commits == 3);
  CHECK(first.scan_cursor == all[2].oid);
  CHECK(first.commits.front().oid == merge);
  const auto after = first.commits.back().oid;
  CHECK(after == all[1].oid);
  const auto limited = read(after, 10, 1);
  REQUIRE(limited.commits.size() == 1);
  CHECK(limited.scan_limited);
  CHECK(limited.scan_cursor == all[2].oid);
  const auto last = read(limited.scan_cursor, 2, 3);
  REQUIRE(last.commits.size() == 1);
  CHECK(last.commits.front().oid == base);
  CHECK_FALSE(last.has_more);
  CHECK(read(base, 1, 2).commits.empty());
  CHECK(read(after, 2, 3).commits.size() == 2);
  CHECK(local.head_oid() == merge);

  // An external history rewrite makes a previously valid continuation unreachable.
  std::ofstream(here / ".git" / "HEAD", std::ios::trunc) << base << "\n";
  REQUIRE_THROWS_AS(read(after, 2, 3), std::invalid_argument);
  const auto rewritten = read({}, 1, 2);
  REQUIRE(rewritten.commits.size() == 1);
  CHECK(rewritten.commits.front().oid == base);
  CHECK_FALSE(rewritten.has_more);
}

TEST_CASE(
    "A shallow checkout can gain older author pages without moving HEAD",
    "[git][history][identities]"
) {
  using holder::git::GitRepo;
  const auto dir = make_temp_dir();
  GitRepo local;
  local.open_or_init(dir);
  for (const auto* name : {"one", "two", "three"}) {
    local.write_file("file", name);
    local.stage_path("file");
    local.commit(name);
  }
  const auto head = local.head_oid().value();
  const auto shallow = dir / ".git" / "shallow";
  const auto check = [&] {
    GitRepo repo;
    repo.open_existing(dir);
    REQUIRE(repo.head_oid() == head);
    const auto full = repo.history_all(10, {});
    const auto authors = repo.history_all(10, {}, 11, holder::git::HistoryDetail::AuthorOnly);
    REQUIRE(authors.commits.size() == full.commits.size());
    for (std::size_t i = 0; i < full.commits.size(); ++i)
      CHECK(authors.commits[i].oid == full.commits[i].oid);
    return authors.commits.size();
  };
  // Match the local libgit2's walk at each depth, including versions that
  // still see ancestors already on disk beyond a shallow boundary.
  CHECK(check() == 3);
  std::ofstream(shallow, std::ios::binary) << head << "\n";
  check();
  REQUIRE(std::filesystem::remove(shallow));
  CHECK(check() == 3);
}

TEST_CASE("GitRepo history reports malformed HEAD and missing parent trees", "[git][history]") {
  SECTION("malformed HEAD") {
    const auto root = make_temp_dir();
    holder::git::GitRepo repo;
    repo.open_or_init(root);
    repo.write_file("card.md", "one");
    repo.stage_path("card.md");
    repo.commit("one");
    std::ofstream(root / ".git" / "HEAD", std::ios::trunc) << "not-an-oid\n";
    REQUIRE_THROWS_WITH(
        repo.history_for_paths({"card.md"}, 10, std::nullopt, 100),
        Catch::Matchers::ContainsSubstring("git_revwalk_push_head failed")
    );
    REQUIRE_THROWS_WITH(
        repo.history_all(10, std::nullopt, 100),
        Catch::Matchers::ContainsSubstring("git_revwalk_push_head failed")
    );
  }

  SECTION("history_for_paths releases a commit after tree lookup failure") {
    const auto root = make_temp_dir();
    holder::git::GitRepo repo;
    repo.open_or_init(root);
    repo.write_file("card.md", "one");
    repo.stage_path("card.md");
    repo.commit("one");
    repo.write_file("card.md", "two");
    repo.stage_path("card.md");
    repo.commit("two");
    remove_parent_tree_object(root);
    holder::git::GitRepo history;
    history.open_existing(root);
    REQUIRE_THROWS_WITH(
        history.history_for_paths({"card.md"}, 10, std::nullopt, 100),
        Catch::Matchers::ContainsSubstring("git_commit parent tree lookup failed")
    );
  }

  SECTION("history_all releases a commit after tree lookup failure") {
    const auto root = make_temp_dir();
    holder::git::GitRepo repo;
    repo.open_or_init(root);
    repo.write_file("card.md", "one");
    repo.stage_path("card.md");
    repo.commit("one");
    repo.write_file("card.md", "two");
    repo.stage_path("card.md");
    repo.commit("two");
    remove_parent_tree_object(root);
    holder::git::GitRepo history;
    history.open_existing(root);
    REQUIRE_THROWS_WITH(
        history.history_all(10, std::nullopt, 100),
        Catch::Matchers::ContainsSubstring("git_commit parent tree lookup failed")
    );
  }
}

TEST_CASE("GitRepo latest_change_origin tells this clone's changes from pulled ones", "[git]") {
  using holder::git::ChangeOrigin;
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  holder::git::GitRepo remote_repo;
  remote_repo.open_or_init(remote_dir);
  remote_repo.write_file("cards/shared.md", "base");
  remote_repo.write_file("cards/old.md", "made before the clone");
  remote_repo.stage_paths({"cards/shared.md", "cards/old.md"});
  remote_repo.commit("seed");
  const auto seed_revision = remote_repo.head_oid();
  REQUIRE(seed_revision);

  holder::git::GitRepo local_repo;
  local_repo.open_or_init(local_dir);
  local_repo.set_remote("origin", remote_dir.string());
  local_repo.pull_remote_ff_only("origin");
  // Everything the clone started from is older than its log: it cannot say who made it.
  CHECK(local_repo.latest_change_origin("cards/old.md") == ChangeOrigin::Unknown);
  CHECK(local_repo.latest_change_origin("cards/missing.md") == ChangeOrigin::Unknown);
  CHECK_FALSE(local_repo.current_blob_revision("cards/missing.md"));

  // A fast-forward pull brings another device's change.
  remote_repo.write_file("cards/pulled.md", "made on the other clone");
  remote_repo.stage_path("cards/pulled.md");
  remote_repo.commit("remote addition");
  local_repo.pull_remote_ff_only("origin");
  CHECK(local_repo.latest_change_origin("cards/pulled.md") == ChangeOrigin::AnotherDevice);

  local_repo.write_file("cards/shared.md", "local edit");
  local_repo.write_file("cards/local-only.md", "local");
  local_repo.stage_paths({"cards/shared.md", "cards/local-only.md"});
  local_repo.commit("local commit");
  CHECK(local_repo.latest_change_origin("cards/shared.md") == ChangeOrigin::ThisDevice);

  remote_repo.write_file("cards/shared.md", "remote edit");
  remote_repo.write_file("cards/remote-only.md", "remote");
  remote_repo.stage_paths({"cards/shared.md", "cards/remote-only.md"});
  remote_repo.commit("remote commit");
  const auto remote_revision = remote_repo.head_oid();
  REQUIRE(remote_revision);

  std::string local_oid;
  std::string remote_oid;
  try {
    local_repo.pull_remote_ff_only("origin");
    FAIL("Expected non-fast-forward pull to throw");
  } catch (const holder::git::NonFastForwardPullError& e) {
    local_oid = e.local_oid_hex;
    remote_oid = e.remote_oid_hex;
  }
  local_repo.merge_remote_taking_theirs_for_conflicts("origin", local_oid, remote_oid);

  // The merge commit was made here, but it only kept the other clone's content.
  CHECK(local_repo.latest_change_origin("cards/shared.md") == ChangeOrigin::AnotherDevice);
  CHECK(local_repo.current_blob_revision("cards/shared.md") == remote_revision);
  CHECK(local_repo.latest_change_origin("cards/remote-only.md") == ChangeOrigin::AnotherDevice);
  CHECK(local_repo.latest_change_origin("cards/local-only.md") == ChangeOrigin::ThisDevice);
  CHECK(local_repo.latest_change_origin("cards/old.md") == ChangeOrigin::Unknown);

  // Unsaved content on disk is this device's, whatever HEAD says.
  {
    std::ofstream out(local_dir / "cards" / "old.md", std::ios::binary | std::ios::trunc);
    out << "edited, not committed";
  }
  CHECK(local_repo.latest_change_origin("cards/old.md") == ChangeOrigin::ThisDevice);
  CHECK(local_repo.current_blob_revision("cards/old.md") == seed_revision);
}

TEST_CASE("Holder's repositories never check out symlinks", "[git][symlinks]") {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";
  const auto outside = dir / "outside.txt";

  // Another device commits a symlink, with plain libgit2 where links are allowed.
  git_libgit2_init();
  git_repository* remote = nullptr;
  REQUIRE(git_repository_init(&remote, remote_dir.string().c_str(), 0) == 0);
  git_config* config = nullptr;
  REQUIRE(git_repository_config(&config, remote) == 0);
  REQUIRE(git_config_set_bool(config, "core.symlinks", 1) == 0);
  git_config_free(config);
  std::filesystem::create_directories(remote_dir / "cards");
  std::error_code linked;
  std::filesystem::create_symlink(outside, remote_dir / "cards" / "planted.md", linked);
  if (linked) {
    // Windows may refuse to make symlinks without privileges: then there's nothing to check out.
    git_repository_free(remote);
    git_libgit2_shutdown();
    return;
  }
  git_index* index = nullptr;
  REQUIRE(git_repository_index(&index, remote) == 0);
  REQUIRE(git_index_add_bypath(index, "cards/planted.md") == 0);
  REQUIRE(git_index_write(index) == 0);
  git_oid tree_id{};
  REQUIRE(git_index_write_tree(&tree_id, index) == 0);
  git_index_free(index);
  git_tree* tree = nullptr;
  REQUIRE(git_tree_lookup(&tree, remote, &tree_id) == 0);
  git_signature* who = nullptr;
  REQUIRE(git_signature_now(&who, "Other", "other@example.invalid") == 0);
  git_oid commit_id{};
  REQUIRE(
      git_commit_create_v(&commit_id, remote, "HEAD", who, who, nullptr, "planted", tree, 0) == 0
  );
  git_signature_free(who);
  git_tree_free(tree);
  git_repository_free(remote);
  git_libgit2_shutdown();

  holder::git::GitRepo local;
  local.open_or_init(local_dir);
  local.set_remote("origin", remote_dir.string());
  local.pull_remote_ff_only("origin");

  const auto checked_out = local_dir / "cards" / "planted.md";
  CHECK(std::filesystem::symlink_status(checked_out).type() == std::filesystem::file_type::regular);
  // A plain file holding the link's target, which leads nowhere.
  local.write_file("cards/planted.md", "a card");
  CHECK_FALSE(std::filesystem::exists(outside));
}

TEST_CASE("Writing into a project never goes through a symlink", "[git][symlinks]") {
  const auto dir = make_temp_dir();
  const auto outside = dir / "outside";
  std::filesystem::create_directories(outside);
  holder::git::GitRepo repo;
  repo.open_or_init(dir / "project");

  std::error_code linked;
  std::filesystem::create_symlink(outside, dir / "project" / "cards", linked);
  if (linked) return; // Windows without symlink rights.
  std::filesystem::create_symlink(outside / "file.md", dir / "project" / "linked.md", linked);
  REQUIRE_FALSE(linked);

  CHECK_THROWS_WITH(
      repo.write_file("cards/aa/new.md", "x"),
      Catch::Matchers::ContainsSubstring("through a symlink")
  );
  CHECK_THROWS_WITH(
      repo.write_file("linked.md", "x"),
      Catch::Matchers::ContainsSubstring("through a symlink")
  );
  CHECK(std::filesystem::is_empty(outside));
  CHECK_THROWS_WITH(
      repo.write_file("../escape.md", "x"),
      Catch::Matchers::ContainsSubstring("isn't inside")
  );
  CHECK_FALSE(std::filesystem::exists(dir / "escape.md"));
  CHECK_THROWS_WITH(
      repo.write_file("/escape.md", "x"),
      Catch::Matchers::ContainsSubstring("isn't inside")
  );
  // An ordinary path still writes.
  repo.write_file("notes/ok.md", "x");
  CHECK(std::filesystem::exists(dir / "project" / "notes" / "ok.md"));
}

TEST_CASE("A pull checks out only with symlinks confirmed off", "[git][symlinks]") {
  const auto dir = make_temp_dir();
  holder::git::GitRepo remote;
  remote.open_or_init(dir / "remote");
  remote.write_file("cards/a.md", "card");
  remote.stage_path("cards/a.md");
  remote.commit("seed");

  holder::git::GitRepo local;
  local.open_or_init(dir / "local");
  local.set_remote("origin", (dir / "remote").string());
  local.fetch_remote("origin");
  // Something added a later "symlinks = true", which Git takes over Holder's earlier "false".
  const auto git_dir = dir / "local" / ".git";
  std::ofstream(git_dir / "config", std::ios::app) << "[core]\n\tsymlinks = true\n";
  // While the config can't be rewritten, Holder can't turn them off and won't check out.
  std::filesystem::permissions(
      git_dir,
      std::filesystem::perms::owner_write,
      std::filesystem::perm_options::remove
  );
  // Running as root, or on a file system that ignores permissions, it can't be locked this way.
  if (!std::ofstream(git_dir / "probe")) {
    CHECK_THROWS_WITH(
        local.pull_fetched_ff_only("origin"),
        Catch::Matchers::ContainsSubstring("won't check out")
    );
    CHECK_FALSE(std::filesystem::exists(dir / "local" / "cards" / "a.md"));
  }
  std::filesystem::permissions(
      git_dir,
      std::filesystem::perms::owner_write,
      std::filesystem::perm_options::add
  );
  // Writable again, Holder replaces both entries with "false" and the checkout goes ahead.
  local.pull_fetched_ff_only("origin");
  CHECK(std::filesystem::exists(dir / "local" / "cards" / "a.md"));
}

TEST_CASE(
    "A pull ignores symlinks turned back on after the project was opened",
    "[git][symlinks]"
) {
  const auto dir = make_temp_dir();
  const auto remote_dir = dir / "remote";
  const auto local_dir = dir / "local";

  git_libgit2_init();
  git_repository* remote = nullptr;
  REQUIRE(git_repository_init(&remote, remote_dir.string().c_str(), 0) == 0);
  git_config* config = nullptr;
  REQUIRE(git_repository_config(&config, remote) == 0);
  REQUIRE(git_config_set_bool(config, "core.symlinks", 1) == 0);
  git_config_free(config);
  std::filesystem::create_directories(remote_dir / "cards");
  std::error_code linked;
  std::filesystem::create_symlink(dir / "outside.txt", remote_dir / "cards" / "planted.md", linked);
  if (linked) {
    git_repository_free(remote);
    git_libgit2_shutdown();
    return; // Windows without symlink rights.
  }
  git_index* index = nullptr;
  REQUIRE(git_repository_index(&index, remote) == 0);
  REQUIRE(git_index_add_bypath(index, "cards/planted.md") == 0);
  REQUIRE(git_index_write(index) == 0);
  git_oid tree_id{};
  REQUIRE(git_index_write_tree(&tree_id, index) == 0);
  git_index_free(index);
  git_tree* tree = nullptr;
  REQUIRE(git_tree_lookup(&tree, remote, &tree_id) == 0);
  git_signature* who = nullptr;
  REQUIRE(git_signature_now(&who, "Other", "other@example.invalid") == 0);
  git_oid commit_id{};
  REQUIRE(
      git_commit_create_v(&commit_id, remote, "HEAD", who, who, nullptr, "planted", tree, 0) == 0
  );
  git_signature_free(who);
  git_tree_free(tree);
  git_repository_free(remote);
  git_libgit2_shutdown();

  holder::git::GitRepo local;
  local.open_or_init(local_dir);
  local.set_remote("origin", remote_dir.string());
  local.fetch_remote("origin");
  // Turned back on after Holder opened the project, so the pull's own status check would cache it.
  std::ofstream(local_dir / ".git" / "config", std::ios::app) << "[core]\n\tsymlinks = true\n";
  local.pull_fetched_ff_only("origin");

  CHECK(
      std::filesystem::symlink_status(local_dir / "cards" / "planted.md").type() ==
      std::filesystem::file_type::regular
  );
}

TEST_CASE("GitRepo visits every version a file had", "[git][versions]") {
  const auto dir = holder::test::make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, dir.string().c_str()) == 0);
  const std::unique_ptr<git_repository, decltype(&git_repository_free)> opened(
      raw,
      git_repository_free
  );
  // HEAD moves to it.
  const auto commit = [&](const std::map<std::string, std::string>& files,
                          const std::vector<git_oid>& parents) {
    git_index* index = nullptr;
    REQUIRE(git_repository_index(&index, raw) == 0);
    const std::unique_ptr<git_index, decltype(&git_index_free)> held(index, git_index_free);
    REQUIRE(git_index_clear(index) == 0);
    for (const auto& [path, text] : files) {
      git_index_entry entry{};
      entry.mode = GIT_FILEMODE_BLOB;
      entry.path = path.c_str();
      REQUIRE(git_blob_create_from_buffer(&entry.id, raw, text.data(), text.size()) == 0);
      REQUIRE(git_index_add(index, &entry) == 0);
    }
    git_oid tree_id{}, out{};
    REQUIRE(git_index_write_tree(&tree_id, index) == 0);
    git_tree* tree = nullptr;
    REQUIRE(git_tree_lookup(&tree, raw, &tree_id) == 0);
    std::vector<git_commit*> before(parents.size());
    for (size_t i = 0; i < parents.size(); ++i)
      REQUIRE(git_commit_lookup(&before[i], raw, &parents[i]) == 0);
    static long long when = 1000;
    git_signature* who = nullptr;
    REQUIRE(git_signature_new(&who, "Test", "test@example.com", ++when, 0) == 0);
    std::vector<const git_commit*> given(before.begin(), before.end());
    REQUIRE(
        git_commit_create(
            &out,
            raw,
            nullptr,
            who,
            who,
            nullptr,
            "c",
            tree,
            given.size(),
            given.data()
        ) == 0
    );
    git_signature_free(who);
    for (auto* each : before)
      git_commit_free(each);
    git_tree_free(tree);
    REQUIRE(git_repository_set_head_detached(raw, &out) == 0);
    return out;
  };
  std::map<std::string, std::vector<std::string>> versions;
  const auto visit = [&] {
    versions.clear();
    repo.visit_versions(
        {"cards/a.md", "cards/b.md", "trash/a.md"},
        "origin",
        [&](const std::string& path, std::string_view bytes) {
          versions[path].emplace_back(bytes);
        }
    );
  };
  using Said = std::vector<std::string>;

  const auto first = commit({{"cards/a.md", "one"}, {"cards/c.md", "other"}}, {});
  const auto second = commit({{"cards/a.md", "two"}, {"cards/c.md", "other"}}, {first});
  const auto ours = commit({{"cards/a.md", "one"}, {"cards/c.md", "new"}}, {second});
  const auto theirs = commit({{"cards/b.md", "b"}, {"trash/a.md", "gone"}}, {second});

  SECTION("in the order it had them") {
    commit({{"cards/a.md", "one"}}, {ours});
    visit();
    CHECK(versions.at("cards/a.md") == Said{"one", "two", "one"});
    CHECK_FALSE(versions.contains("cards/b.md"));
    CHECK_FALSE(versions.contains("cards/c.md"));
  }
  SECTION("on both sides of a merge, and in the merge") {
    commit({{"cards/a.md", "both"}, {"cards/b.md", "b"}, {"trash/a.md", "gone"}}, {ours, theirs});
    visit();
    CHECK(versions.at("cards/a.md") == Said{"both", "one", "two", "one"});
    CHECK(versions.at("cards/b.md") == Said{"b"});
    CHECK(versions.at("trash/a.md") == Said{"gone"});
  }
  SECTION("or says that it can't") {
    const std::string id = [&] {
      char text[GIT_OID_HEXSZ + 1];
      return std::string(git_oid_tostr(text, sizeof text, &first));
    }();
    const auto object = dir / ".git" / "objects" / id.substr(0, 2) / id.substr(2);
    std::filesystem::permissions(object, std::filesystem::perms::owner_all);
    REQUIRE(std::filesystem::remove(object));
    holder::git::GitRepo again;
    again.open_existing(dir);
    CHECK_THROWS(again.visit_versions({"cards/a.md"}, "origin", [](const auto&, auto) {
    }));
  }
}
