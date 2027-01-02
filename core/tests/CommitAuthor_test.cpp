#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "git/CommitAuthor.h"
#include "git/GitRepo.h"
#include "model/ConflictError.h"

#include <git2.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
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

TEST_CASE(
    "An offline save can stay anonymous or use a stable local pseudonym",
    "[git][identities]"
) {
  Project project;
  using Mode = git::AuthorMode;
  using Source = git::AuthorSource;
  const auto fallback = "Holder <holder@localhost>";
  CHECK(project.repo.save_author().source == Source::Anonymous);
  CHECK(project.change() == fallback);
  auto first = project.repo.save_author(Mode::Pseudonym);
  CHECK_FALSE(first.revision);
  CHECK(first.author.email.ends_with("@holder.invalid"));
  CHECK(project.change() == fallback);
  const auto picked = project.repo.set_save_author({first.mode, first.author, {}});
  const auto alias = "Contributor <" + first.author.email + ">";
  CHECK(project.change() == alias);
  project.set_own("Alice", "alice@example.org");
  const git::CommitAuthorScope account([](const std::string&) {
    return git::CommitAuthor{"alice", "2+alice@users.noreply.github.com"};
  });
  project.repo.open_existing(project.dir);
  CHECK(project.change() == alias);
  CHECK_THROWS_AS(
      project.repo.set_save_author({first.mode, first.author, {}}),
      holder::model::ConflictError
  );
  const auto next = project.repo.save_author(Mode::Anonymous);
  const auto hidden = project.repo.set_save_author({next.mode, next.author, picked.revision});
  CHECK(project.change() == fallback);
  CHECK(project.repo.save_author(Mode::Pseudonym).author == first.author);
  CHECK(project.repo.save_author(Mode::Git).author.email == "alice@example.org");
  const auto automatic = project.repo.save_author(Mode::Automatic);
  project.repo.set_save_author({automatic.mode, automatic.author, hidden.revision});
  CHECK(project.change() == "Alice <2+alice@users.noreply.github.com>");
}

TEST_CASE("A Git or GitHub author inherited through Home stays pinned", "[git][identities]") {
  Project here, there;
  using Mode = git::AuthorMode;
  const auto mode = GENERATE(Mode::Git, Mode::Github);
  here.set_own("Alice", "alice@example.org");
  there.set_own("Bob", "bob@example.org");
  std::string user = "alice";
  const git::CommitAuthorScope account([&](const std::string&) {
    return git::CommitAuthor{user, "42+" + user + "@users.noreply.github.com"};
  });
  const auto first = here.repo.save_author(mode);
  here.repo.set_save_author({mode, first.author, {}});
  user = "bob";
  const auto setting = here.repo.save_author_setting();
  REQUIRE(setting);
  there.repo.inherit_save_author(setting->encoded);
  CHECK(there.repo.save_author().source == git::AuthorSource::Unavailable);
  CHECK(there.change() == "Holder <holder@localhost>");
  user = "alice";
  there.set_own("Alice", "alice@example.org");
  CHECK(
      there.change() == (mode == Mode::Git ? "Alice <alice@example.org>"
                                           : "alice <42+alice@users.noreply.github.com>")
  );
  const auto local = there.repo.save_author();
  there.repo.set_save_author({Mode::Anonymous, {"Holder", "holder@localhost"}, local.revision});
  there.repo.inherit_save_author(setting->encoded);
  CHECK(there.change() == "Holder <holder@localhost>");
}

TEST_CASE("A choice saved right after another is used", "[git][identities]") {
  Project project;
  using Mode = git::AuthorMode;
  using Source = git::AuthorSource;
  const auto preview = project.repo.save_author(Mode::Pseudonym);
  project.repo.set_save_author({preview.mode, preview.author, {}});
  CHECK(project.repo.save_author().source == Source::Pseudonym);
  // Some file systems and builds of libgit2 can't tell these two files apart by time and size.
  const auto config = project.dir / ".git" / "config";
  const auto saved = std::filesystem::last_write_time(config);
  std::ifstream in(config, std::ios::binary);
  std::string text(std::istreambuf_iterator<char>(in), {});
  in.close();
  const std::string before = "pseudonym", after = "anonymous";
  const auto at = text.find(before);
  REQUIRE(at != std::string::npos);
  text.replace(at, before.size(), after);
  std::ofstream(config, std::ios::binary) << text;
  std::filesystem::last_write_time(config, saved);
  CHECK(project.repo.save_author().source == Source::Anonymous);
  CHECK(project.change() == "Holder <holder@localhost>");
}

TEST_CASE(
    "An explicit Git or GitHub pair never switches to a different address",
    "[git][identities]"
) {
  using Mode = git::AuthorMode;
  using Source = git::AuthorSource;
  Project project;
  const auto fallback = "Holder <holder@localhost>";
  const git::CommitAuthor signed_in{"alice", "42+alice@users.noreply.github.com"};
  std::optional<git::CommitAuthor> active = signed_in;
  const git::CommitAuthorScope account([&](const std::string&) {
    return active;
  });
  project.repo.set_remote("origin", "git@github.com:alice/notes.git");
  CHECK(project.repo.save_author(Mode::Git).source == Source::Unavailable);
  project.set_own("A. Author", "alice@example.org");
  CHECK(project.change() == "A. Author <42+alice@users.noreply.github.com>");
  const auto preview = project.repo.save_author(Mode::Github);
  REQUIRE(preview.author == signed_in);
  const git::AuthorChoice pin{Mode::Github, preview.author, {}};
  active.reset();
  const auto config_text = [&] {
    std::ifstream in(project.dir / ".git" / "config", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  };
  const auto before = config_text();
  CHECK_THROWS_AS(project.repo.set_save_author(pin), holder::model::ConflictError);
  CHECK(config_text() == before);
  CHECK_FALSE(std::filesystem::exists(project.dir / ".git" / "config.lock"));
  active = signed_in;
  const auto saved = project.repo.set_save_author(pin);
  CHECK(project.change() == "alice <42+alice@users.noreply.github.com>");
  active.reset();
  CHECK(project.repo.save_author().source == Source::Unavailable);
  CHECK(project.change() == fallback);
  active = git::CommitAuthor{"bob", "1+bob@users.noreply.github.com"};
  CHECK(project.change() == fallback);
  active = signed_in;
  project.repo.set_remote("origin", "https://example.org/alice/notes.git");
  CHECK(project.change() == fallback);
  project.repo.set_remote("origin", "https://github.com/alice/notes.git");
  CHECK(project.change() == "alice <42+alice@users.noreply.github.com>");
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, project.dir.string().c_str()) == 0);
  CHECK(git_remote_set_pushurl(raw, "origin", "https://elsewhere.example/alice/notes.git") == 0);
  git_repository_free(raw);
  CHECK(project.repo.save_author(Mode::Github).source == Source::Unavailable);
  CHECK(project.change() == fallback);
  auto config = project.repo.save_author(Mode::Git);
  project.repo.set_save_author({Mode::Git, config.author, saved.revision});
  CHECK(project.change() == "A. Author <alice@example.org>");
  project.set_own("B. Author", "alice@example.org");
  CHECK(project.change() == fallback);
  project.set_own("A. Author", "bob@example.org");
  CHECK(project.change() == fallback);
  CHECK(project.repo.save_author().mode == Mode::Git);
  CHECK(project.repo.save_author(Mode::Git).author.email == "bob@example.org");
}

TEST_CASE("An unreadable author preference fails closed and can be replaced", "[git][identities]") {
  Project project;
  project.set_own("Private", "private@example.org");
  std::ofstream(project.dir / ".git" / "config", std::ios::app)
      << "\n[holder]\n\tsaveAuthor = broken\n";
  CHECK(project.repo.save_author().source == git::AuthorSource::Invalid);
  CHECK(project.change() == "Holder <holder@localhost>");
  const git::CommitAuthor custom{"Zoë \"A\" Smith", "zoe@example.org"};
  project.repo.set_save_author({git::AuthorMode::Custom, custom, {}});
  CHECK(project.change() == "Zoë \"A\" Smith <zoe@example.org>");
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
