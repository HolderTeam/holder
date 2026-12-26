// What Holder does about Git's own lock files: clears old leftovers, leaves one that may be in
// use, and removes them all only when asked.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardMutation.h"
#include "card/CardPaths.h"
#include "core_test_helpers.h"
#include "git/GitLocks.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "platform/Fs.h"
#include "project/ProjectRepo.h"

#include <git2.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

// Old enough to be a leftover.
constexpr auto kOld = holder::git::LEFTOVER_LOCK_AGE + 1min;

void make_lock(const fs::path& path, std::chrono::minutes age) {
  fs::create_directories(path.parent_path());
  std::ofstream(path).close();
  fs::last_write_time(path, fs::file_time_type::clock::now() - age);
}

// A repository this process hasn't opened through Holder yet.
struct Unopened {
  fs::path root = holder::test::make_temp_dir() / "project";
  fs::path git = root / ".git";

  Unopened() {
    git_libgit2_init();
    git_repository* repo = nullptr;
    REQUIRE(git_repository_init(&repo, root.string().c_str(), 0) == 0);
    git_repository_free(repo);
  }
};

struct Host {
  fs::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string project_id;
  std::string card_id;

  Host() {
    context.projects_root = dir / "projects";
    contract::NewProject project;
    project.name = "Notes";
    project.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    project_id = contract::create_project(context, project).project_id;
    contract::NewCard card;
    card.title = "Card";
    card.content = "Before";
    card_id = contract::create_card(context, project_id, card).card_id;
  }

  fs::path root() { return holder::project::ProjectRepo(db).get(project_id)->root_path; }

  // The path of the current branch's lock.
  fs::path branch_lock() {
    std::ifstream in(root() / ".git" / "HEAD");
    std::string line;
    std::getline(in, line);
    return root() / ".git" / (line.substr(std::string("ref: ").size()) + ".lock");
  }

  // Moves the project, so that its next use counts as this process's first, as after a restart.
  void restart() {
    const auto from = root();
    const auto to = from.parent_path() / "restarted";
    fs::rename(from, to);
    db.exec(
        "UPDATE projects SET root_path = '" + to.string() + "' WHERE project_id = '" + project_id +
        "';"
    );
  }

  // Leaves a change half made, as a Holder killed part-way does.
  void interrupt() {
    const auto path = holder::core::card_rel_path(card_id);
    holder::core::RealFs files;
    holder::card::CardMutation mutation(files, root(), {path}, {{path, "Half written"}});
    mutation.begin();
    files.write_file(root() / path, "Half written");
  }

  void save(const std::string& content) {
    contract::CardUpdate update;
    update.content = content;
    update.overwrite = true;
    contract::update_card(context, project_id, card_id, update);
  }

  // Whether the card's file is exactly what the last commit has.
  bool committed() {
    holder::git::GitRepo repo;
    repo.open_existing(root());
    return repo.path_is_clean(holder::core::card_rel_path(card_id));
  }

  std::string content() { return contract::get_card(context, project_id, card_id).content; }
};

} // namespace

TEST_CASE("Old locks from before Holder opened the project are cleared", "[git][locks]") {
  const Unopened repo;
  const std::vector<fs::path> locks{
      "index.lock",
      "HEAD.lock",
      "config.lock",
      "packed-refs.lock",
      "refs/heads/master.lock",
      "refs/heads/topic/one.lock",
      "refs/remotes/origin/main.lock"
  };
  for (const auto& lock : locks)
    make_lock(repo.git / lock, kOld);

  holder::git::GitRepo git;
  git.open_existing(repo.root);

  for (const auto& lock : locks) {
    INFO(lock.string());
    CHECK_FALSE(fs::exists(repo.git / lock));
  }
}

TEST_CASE("A lock that may be in use is left alone", "[git][locks]") {
  const Unopened repo;
  const auto lock = repo.git / "index.lock";
  holder::git::GitRepo git;

  SECTION("it's recent, until it has gone unchanged long enough") {
    make_lock(lock, 1min);
    git.open_existing(repo.root);
    CHECK(fs::exists(lock));

    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, repo.root.string().c_str()) == 0);
    const auto now = fs::file_time_type::clock::now();
    holder::git::clear_leftover_locks(raw, now + holder::git::LEFTOVER_LOCK_AGE - 2min);
    CHECK(fs::exists(lock));
    holder::git::clear_leftover_locks(raw, now + holder::git::LEFTOVER_LOCK_AGE);
    CHECK_FALSE(fs::exists(lock));
    git_repository_free(raw);
  }
  SECTION("it appeared after Holder opened the project, however old it looks") {
    git.open_existing(repo.root);
    make_lock(lock, kOld);
    git.open_existing(repo.root);
    CHECK(fs::exists(lock));
  }
  SECTION("it changed after Holder opened the project") {
    make_lock(lock, 1min);
    git.open_existing(repo.root);
    make_lock(lock, kOld);
    git.open_existing(repo.root);
    CHECK(fs::exists(lock));
  }
}

TEST_CASE("A locked project says so, and saves once its locks are cleared", "[git][locks]") {
  Host host;
  const auto index = host.root() / ".git" / "index.lock";
  const auto branch = host.branch_lock();
  const auto lock = GENERATE(true, false) ? index : branch;
  INFO(lock.string());
  make_lock(lock, kOld);

  REQUIRE_THROWS_AS(host.save("After"), contract::RepositoryLocked);
  CHECK(fs::exists(lock));
  CHECK(host.content().find("Before") != std::string::npos);
  CHECK(host.committed());

  const auto cleared = contract::clear_git_locks(host.context, host.project_id);
  CHECK(
      cleared.removed == std::vector{lock.lexically_relative(host.root() / ".git").generic_string()}
  );
  CHECK(host.content().find("Before") != std::string::npos);
  host.save("After");
  CHECK(host.content().find("After") != std::string::npos);
  CHECK(host.committed());
  CHECK(contract::clear_git_locks(host.context, host.project_id).removed.empty());
}

TEST_CASE("A folder where a lock goes stops a save before it writes", "[git][locks]") {
  Host host;
  const auto folder = [&] {
    return host.root() / ".git" / "index.lock";
  };
  fs::create_directories(folder());
  fs::last_write_time(folder(), fs::file_time_type::clock::now() - kOld);
  REQUIRE_THROWS_AS(host.save("After"), contract::RepositoryLocked);
  CHECK(host.committed());

  // Not cleared without being asked, however old, nor with something in it when asked.
  host.restart();
  REQUIRE_THROWS_AS(host.save("After"), contract::RepositoryLocked);
  std::ofstream(folder() / "note.txt") << "Someone's.";
  REQUIRE_THROWS_AS(
      contract::clear_git_locks(host.context, host.project_id),
      contract::RepositoryLocked
  );
  REQUIRE(fs::exists(folder() / "note.txt"));

  fs::remove(folder() / "note.txt");
  CHECK(
      contract::clear_git_locks(host.context, host.project_id).removed ==
      std::vector<std::string>{"index.lock"}
  );
  host.save("After");
  CHECK(host.content().find("After") != std::string::npos);
  CHECK(host.committed());
}

TEST_CASE("With no branch checked out, a lock on HEAD stops a save", "[git][locks]") {
  Host host;
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, host.root().string().c_str()) == 0);
  REQUIRE(git_repository_detach_head(raw) == 0);
  git_repository_free(raw);
  make_lock(host.root() / ".git" / "HEAD.lock", 1min);

  REQUIRE_THROWS_AS(host.save("After"), contract::RepositoryLocked);
  CHECK(host.content().find("Before") != std::string::npos);
  CHECK(host.committed());

  contract::clear_git_locks(host.context, host.project_id);
  host.save("After");
  CHECK(host.committed());
}

TEST_CASE("Clearing the locks of a project that doesn't exist is not found", "[git][locks]") {
  Host host;
  REQUIRE_THROWS_AS(contract::clear_git_locks(host.context, "missing"), contract::NotFound);
}

TEST_CASE("A save after a restart clears the locks a killed Holder left", "[git][locks]") {
  Host host;
  host.restart();
  const auto index = host.root() / ".git" / "index.lock";
  make_lock(index, kOld);
  make_lock(host.branch_lock(), kOld);

  host.save("After");

  CHECK(host.content().find("After") != std::string::npos);
  CHECK_FALSE(fs::exists(index));
  CHECK_FALSE(fs::exists(host.branch_lock()));
}

TEST_CASE("Leftover locks are cleared before an interrupted change is recovered", "[git][locks]") {
  Host host;
  host.interrupt();
  host.restart();
  make_lock(host.root() / ".git" / "index.lock", kOld);
  make_lock(host.branch_lock(), kOld);

  CHECK(host.content().find("Before") != std::string::npos);
  host.save("After");
  CHECK(host.content().find("After") != std::string::npos);
  CHECK_FALSE(holder::card::CardMutation::pending(host.root()));
}
