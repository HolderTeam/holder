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

  Project() {
    git_libgit2_init();
    repo.open_or_init(dir);
  }
  ~Project() {
    git_libgit2_shutdown();
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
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
