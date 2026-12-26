#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "git/CommitAuthor.h"
#include "git/GitRepo.h"

#include <git2.h>

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace git = holder::git;

namespace {

struct Project {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("holder_commit_author_" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  git::GitRepo repo;
  int changes = 0;

  // Without the settings of whoever runs the tests.
  Project() {
    git_libgit2_init();
    for (const auto level :
         {GIT_CONFIG_LEVEL_GLOBAL, GIT_CONFIG_LEVEL_XDG, GIT_CONFIG_LEVEL_SYSTEM})
      REQUIRE(git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, level, (dir / "none").c_str()) == 0);
    repo.open_or_init(dir);
  }
  ~Project() {
    for (const auto level :
         {GIT_CONFIG_LEVEL_GLOBAL, GIT_CONFIG_LEVEL_XDG, GIT_CONFIG_LEVEL_SYSTEM})
      git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, level, nullptr);
    git_libgit2_shutdown();
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
  }

  // As `git config user.name` and `user.email` do; without an email, only the name.
  void set_own(const char* name, const char* email) {
    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, dir.string().c_str()) == 0);
    git_config* config = nullptr;
    REQUIRE(git_repository_config(&config, raw) == 0);
    CHECK(git_config_set_string(config, "user.name", name) == 0);
    if (email) CHECK(git_config_set_string(config, "user.email", email) == 0);
    git_config_free(config);
    git_repository_free(raw);
  }

  // Who made a change, as "name <email>".
  std::string change() {
    repo.write_file("card.md", std::to_string(++changes));
    repo.stage_path("card.md");
    repo.commit("Update card");
    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, dir.string().c_str()) == 0);
    git_oid head{};
    REQUIRE(git_reference_name_to_id(&head, raw, "HEAD") == 0);
    git_commit* commit = nullptr;
    REQUIRE(git_commit_lookup(&commit, raw, &head) == 0);
    const auto* author = git_commit_author(commit);
    const auto* committer = git_commit_committer(commit);
    const auto said = std::string(author->name) + " <" + author->email + ">";
    CHECK(std::string(committer->name) + " <" + committer->email + ">" == said);
    git_commit_free(commit);
    git_repository_free(raw);
    return said;
  }
};

} // namespace

TEST_CASE("Commits name whoever the host says is making them", "[git]") {
  Project project;
  const auto usual = project.change();
  {
    const git::CommitAuthorScope scope([](const std::string& remote) {
      return remote == "git@example.com:alice/notes.git"
                 ? std::optional(git::CommitAuthor{"bob", "bob@example.com"})
                 : std::nullopt;
    });
    CHECK(project.change() == usual); // no remote
    project.repo.set_remote("origin", "git@example.com:alice/notes.git");
    CHECK(project.change() == "bob <bob@example.com>");
    {
      const git::CommitAuthorScope other([](const std::string&) {
        return git::CommitAuthor{"carol", "carol@example.com"};
      });
      CHECK(project.change() == "carol <carol@example.com>");
    }
    CHECK(project.change() == "bob <bob@example.com>");
    project.repo.set_remote("origin", "git@example.com:alice/other.git");
    CHECK(project.change() == usual);
  }
  project.repo.set_remote("origin", "git@example.com:alice/notes.git");
  CHECK(project.change() == usual);
}

TEST_CASE("A change is saved even when its author can't be told", "[git]") {
  Project project;
  const auto usual = project.change();
  {
    const git::CommitAuthorScope scope([](const std::string&) -> std::optional<git::CommitAuthor> {
      throw std::runtime_error("the keyring is locked");
    });
    CHECK(project.change() == usual);
  }
  const git::CommitAuthorScope scope([](const std::string&) {
    return git::CommitAuthor{"", ""};
  });
  CHECK(project.change() == usual);
}

TEST_CASE("A name set in Git goes with the account's address", "[git]") {
  Project project;
  project.set_own("Alice Smith", "alice@example.com");
  CHECK(project.change() == "Alice Smith <alice@example.com>");
  const git::CommitAuthorScope scope([](const std::string&) {
    return git::CommitAuthor{"alice", "2+alice@users.noreply.github.com"};
  });
  CHECK(project.change() == "Alice Smith <2+alice@users.noreply.github.com>");
}

TEST_CASE("A name set in Git without an email is still used", "[git]") {
  Project project;
  const git::CommitAuthorScope scope([](const std::string&) {
    return git::CommitAuthor{"alice", "2+alice@users.noreply.github.com"};
  });
  project.set_own("Alice Smith", nullptr);
  CHECK(project.change() == "Alice Smith <2+alice@users.noreply.github.com>");
  // Names that Git can't write.
  for (const auto* name : {"", " ", "Alice <alice>"}) {
    CAPTURE(name);
    project.set_own(name, nullptr);
    CHECK(project.change() == "alice <2+alice@users.noreply.github.com>");
  }
}

TEST_CASE("Usernames are read from the addresses services give accounts", "[git]") {
  CHECK(git::username_in("2+bob@users.noreply.github.com") == "bob");
  CHECK(git::username_in("bob@users.noreply.github.com") == "bob");
  CHECK(git::username_in("2-bob@users.noreply.github.com") == "2-bob");
  CHECK(git::username_in("2-bob@users.noreply.gitlab.com") == "bob");
  CHECK(git::username_in("bob@noreply.codeberg.org") == "bob");
  for (const auto* other :
       {"",
        "bob",
        "bob@example.com",
        "holder@localhost",
        "@noreply.example.com",
        "2+@users.noreply.github.com"}) {
    CAPTURE(other);
    CHECK_FALSE(git::username_in(other));
  }
}
