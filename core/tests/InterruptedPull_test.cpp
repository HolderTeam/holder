#include "git/InterruptedPull.h"

#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "resource/ResourceStore.h"
#include "sync/ProjectSyncOperation.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <git2.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// One device renames it and the other edits it.
constexpr const char* kMerged = "11111111-1111-4111-8111-111111111111";
// Both edit the same line.
constexpr const char* kClash = "22222222-2222-4222-8222-222222222222";
// Edited here, moved to Trash there.
constexpr const char* kTrashedThere = "33333333-3333-4333-8333-333333333333";
// Moved to Trash here, edited there.
constexpr const char* kTrashedHere = "44444444-4444-4444-8444-444444444444";
// Changed here only.
constexpr const char* kOnlyHere = "55555555-5555-4555-8555-555555555555";
constexpr const char* kResource = "66666666-6666-4666-8666-666666666666";

// Git can write a file with Windows line endings.
std::string unix_lines(std::string text) {
  std::erase(text, '\r');
  return text;
}

std::string windows_lines(const std::string& text) {
  std::string lines;
  for (const char c : text)
    lines += c == '\n' ? std::string("\r\n") : std::string(1, c);
  return lines;
}

void write(const fs::path& path, const std::string& text) {
  std::ofstream(path, std::ios::binary) << text;
}

// Holder's Git, which stops at the [stop_at]th change and does nothing more.
class StoppingGit final : public holder::git::GitOps {
 public:
  explicit StoppingGit(int stop_at)
      : left_(stop_at) {}
  bool stopped() const { return left_ <= 0; }

  void open_or_init(const fs::path& dir) override { git_.open_or_init(dir); }
  void open_for_writing(const fs::path& dir) override { git_.open_for_writing(dir); }
  void write_file(const fs::path& path, const std::string& content) override {
    if (left_ == 1) {
      // Cut short, as a write can be.
      std::ofstream(git_.repo_dir() / path, std::ios::binary)
          << content.substr(0, content.size() / 2);
    }
    step();
    git_.write_file(path, content);
  }
  void stage_path(const fs::path& path) override { step(), git_.stage_path(path); }
  void remove_path(const fs::path& path) override { step(), git_.remove_path(path); }
  void commit(const std::string& message) override { step(), git_.commit(message); }
  void set_remote(const std::string& name, const std::string& url) override {
    git_.set_remote(name, url);
  }
  void remove_remote(const std::string& name) override { git_.remove_remote(name); }
  void pull_remote_ff_only(const std::string& name) override { git_.pull_remote_ff_only(name); }
  void fetch_remote(const std::string& name) override { git_.fetch_remote(name); }
  void pull_fetched_ff_only(const std::string& name) override { git_.pull_fetched_ff_only(name); }
  std::optional<std::string> fetched_remote_oid_hex(const std::string& name) override {
    return git_.fetched_remote_oid_hex(name);
  }
  holder::git::RemoteProbeResult probe_remote(const std::string& name) override {
    return git_.probe_remote(name);
  }
  holder::git::PushResult push_branch(
      const std::string& name,
      const std::string& branch,
      bool upstream
  ) override {
    return git_.push_branch(name, branch, upstream);
  }
  holder::git::GitRepo::DivergedMergeResult merge_remote_taking_theirs_for_conflicts(
      const std::string& name,
      const std::string& local,
      const std::string& remote
  ) override {
    const auto merged = git_.merge_remote_taking_theirs_for_conflicts(name, local, remote);
    step(); // After the merge, which is where everything else was lost.
    return merged;
  }
  holder::git::GitRepo::DivergedMergeResult merge_unrelated_remote_taking_theirs(
      const std::string& name,
      const std::string& local,
      const std::string& remote
  ) override {
    const auto merged = git_.merge_unrelated_remote_taking_theirs(name, local, remote);
    step();
    return merged;
  }
  std::optional<std::string> read_blob_at(const std::string& commit, const fs::path& path)
      override {
    return git_.read_blob_at(commit, path);
  }
  fs::path repo_dir() const override { return git_.repo_dir(); }

 private:
  void step() {
    if (left_ > 0) --left_;
    if (left_ == 0) throw std::runtime_error("Holder stopped");
  }
  holder::git::RealGitOps git_;
  int left_;
};

struct Device {
  Device(const fs::path& dir, const std::string& name)
      : root(dir / name),
        db(holder::test::open_db_with_schema(dir / (name + ".db"))),
        fts(db) {}

  holder::model::Project project() { return holder::project::ProjectRepo(db).list().at(0); }
  holder::card::CardStore cards() { return {db, &fts, nullptr, &git}; }

  void add(const std::string& id, const std::string& title) {
    holder::model::Card card;
    card.card_id = id;
    card.project_id = project().project_id;
    card.title = title;
    card.created_at = card.updated_at = 1;
    cards().create(card, "first\n");
  }
  void put_resource(const std::string& label, const std::string& creator, long long now) {
    holder::model::ResourceBundle bundle;
    bundle.resource =
        {kResource, project().project_id, "book", label, {{"creator", {creator}}}, 1, now};
    holder::resource::ResourceStore(db, nullptr, &git).put(bundle);
  }
  holder::sync::ProjectSyncResult sync(holder::git::GitOps& with, bool pull, bool push) {
    return holder::sync::run_project_sync(
        db,
        &fts,
        with,
        project().project_id,
        {.pull = pull, .push = push, .branch = "", .now = 9}
    );
  }
  // The text of every card, by title, and which are in Trash.
  std::multimap<std::string, std::string> contents() {
    std::multimap<std::string, std::string> all;
    for (const auto& card : holder::card::CardRepo(db).list_all(project().project_id))
      all.emplace(
          card.title + (card.deleted_at ? " in Trash" : ""),
          unix_lines(cards().get_content(card).value_or("unreadable"))
      );
    return all;
  }
  // As Git for Windows is set up.
  void use_windows_lines() {
    git.open_or_init(root);
    git_repository* repo = nullptr;
    git_config* config = nullptr;
    REQUIRE(git_repository_open(&repo, root.string().c_str()) == 0);
    REQUIRE(git_repository_config(&config, repo) == 0);
    REQUIRE(git_config_set_bool(config, "core.autocrlf", true) == 0);
    git_config_free(config);
    git_repository_free(repo);
  }
  // Windows can't delete a repository that's still open.
  void close_git() { git.open_or_init(root.parent_path() / "elsewhere"); }
  std::string head() {
    holder::git::GitRepo repo;
    repo.open_or_init(root);
    return repo.head_oid().value();
  }
  int differences() {
    git_repository* repo = nullptr;
    git_status_list* list = nullptr;
    REQUIRE(git_repository_open(&repo, root.string().c_str()) == 0);
    git_status_options options{};
    git_status_options_init(&options, GIT_STATUS_OPTIONS_VERSION);
    options.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED;
    REQUIRE(git_status_list_new(&list, repo, &options) == 0);
    const int count = static_cast<int>(git_status_list_entrycount(list));
    for (int i = 0; i < count; ++i) {
      const auto* entry = git_status_byindex(list, i);
      const auto* delta = entry->index_to_workdir ? entry->index_to_workdir : entry->head_to_index;
      UNSCOPED_INFO(delta->old_file.path << " " << entry->status);
    }
    git_status_list_free(list);
    git_repository_free(repo);
    return count;
  }

  fs::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts;
  holder::git::RealGitOps git;
};

// "here" pulls from "there", and both have changed the same things since they last synced.
struct TwoDevices {
  explicit TwoDevices(bool encrypted, bool diverge = true, bool windows_lines = false)
      : dir(holder::test::make_temp_dir()),
        keystore(
            (fs::create_directories(dir / "keys"), "HOLDER_TEST_KEYSTORE_DIR"),
            (dir / "keys").string()
        ),
        there(dir, "there"),
        here(dir, "here") {
    holder::model::Project project;
    project.name = "Groceries";
    project.root_path = there.root.string();
    project.privacy_mode = encrypted ? "encrypted_git" : "plain";
    project.created_at = project.updated_at = 1;
    holder::project::ProjectStore(there.db, &there.git)
        .create(project, holder::identity::uuid_v4, std::nullopt);
    there.add(kMerged, "Merged");
    there.add(kClash, "Clash");
    there.add(kTrashedThere, "Trashed there");
    there.add(kTrashedHere, "Trashed here");
    there.add(kOnlyHere, "Only here");
    there.put_resource("Book", "A", 2);

    project = there.project();
    project.root_path = here.root.string();
    project.git_remote_url = there.root.string();
    holder::project::ProjectRepo(here.db).create(project);
    if (windows_lines) here.use_windows_lines();
    REQUIRE(here.sync(here.git, true, false).succeeded());

    there.cards().update_content(kMerged, "theirs\n", std::nullopt, 3);
    there.cards().update_content(kClash, "theirs\n", std::nullopt, 3);
    there.cards().trash(kTrashedThere, 3);
    there.cards().update_content(kTrashedHere, "theirs\n", std::nullopt, 3);
    there.put_resource("Book", "Theirs", 3);
    if (!diverge) return;
    here.cards().update_content(kMerged, "first\n", std::string("Renamed"), 4);
    here.cards().update_content(kClash, "mine\n", std::nullopt, 4);
    here.cards().update_content(kTrashedThere, "mine\n", std::nullopt, 4);
    here.cards().trash(kTrashedHere, 4);
    here.cards().update_content(kOnlyHere, "mine\n", std::nullopt, 4);
    here.put_resource("Mine", "A", 4);
  }

  void check_settled(bool saved = false) {
    std::multimap<std::string, std::string> both{
        {"Clash", "theirs\n"},
        {"Clash (conflicted copy)", "mine\n"},
        {"Only here", "mine\n"},
        {"Renamed", "theirs\n"},
        {"Trashed here", "theirs\n"},
        {"Trashed there", "mine\n"},
    };
    if (saved) both.emplace("New", "first\n");
    CHECK(here.contents() == both);
    const auto resource =
        holder::resource::ResourceStore(here.db, nullptr, &here.git).get(kResource);
    REQUIRE(resource);
    CHECK(resource->resource.label == "Mine");
    CHECK(resource->resource.metadata == holder::model::ResourceMetadata{{"creator", {"Theirs"}}});
    CHECK(here.differences() == 0);
    CHECK_FALSE(holder::git::pull_interrupted(here.root));
  }

  fs::path dir;
  holder::test::EnvGuard keystore;
  Device there;
  Device here;
};

struct Opened {
  explicit Opened(const fs::path& root) {
    REQUIRE(git_repository_open(&repo, root.string().c_str()) == 0);
  }
  ~Opened() {
    git_object_free(commit);
    git_repository_free(repo);
  }
  void find(const std::string& name) {
    REQUIRE(git_revparse_single(&commit, repo, name.c_str()) == 0);
  }
  git_repository* repo = nullptr;
  git_object* commit = nullptr;
};

void move_branch(const fs::path& root, const std::string& to) {
  Opened git(root);
  git.find(to);
  REQUIRE(git_reset(git.repo, git.commit, GIT_RESET_HARD, nullptr) == 0);
}

// The files only, not what is staged.
void check_out_files(const fs::path& root, const std::string& commit) {
  Opened git(root);
  git.find(commit);
  git_checkout_options options{};
  git_checkout_options_init(&options, GIT_CHECKOUT_OPTIONS_VERSION);
  options.checkout_strategy = GIT_CHECKOUT_FORCE | GIT_CHECKOUT_REMOVE_UNTRACKED |
                              GIT_CHECKOUT_DONT_UPDATE_INDEX;
  REQUIRE(git_checkout_tree(git.repo, git.commit, &options) == 0);
}

std::string resolve(const fs::path& root, const std::string& name) {
  Opened git(root);
  git.find(name);
  char text[GIT_OID_HEXSZ + 1]{};
  return git_oid_tostr(text, sizeof(text), git_object_id(git.commit));
}

std::string git_branch(const fs::path& root) {
  Opened git(root);
  git_reference* head = nullptr;
  REQUIRE(git_repository_head(&head, git.repo) == 0);
  const std::string name = git_reference_shorthand(head);
  git_reference_free(head);
  return name;
}

int local_branches(const fs::path& root) {
  Opened git(root);
  git_branch_iterator* branches = nullptr;
  REQUIRE(git_branch_iterator_new(&branches, git.repo, GIT_BRANCH_LOCAL) == 0);
  int count = 0;
  git_reference* branch = nullptr;
  for (git_branch_t type{}; git_branch_next(&branch, &type, branches) == 0; ++count)
    git_reference_free(branch);
  git_branch_iterator_free(branches);
  return count;
}

std::string read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return unix_lines({std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()});
}

} // namespace

namespace {

// What happens first after the interruption.
enum class First { Pull, Push, Save };

// Stops a pull at each change it makes to the project in turn.
void stop_everywhere(bool encrypted, First first, bool windows_lines = false) {
  bool finished = false;
  int stops = 0;
  while (!finished) {
    CAPTURE(stops);
    TwoDevices devices(encrypted, true, windows_lines);
    auto& here = devices.here;
    const auto before = here.head();
    StoppingGit stopping(++stops);
    finished = here.sync(stopping, true, false).succeeded();
    CHECK(finished != stopping.stopped());
    CHECK(holder::git::pull_interrupted(here.root) != finished);
    const bool save = first == First::Save && !finished;
    if (first == First::Push && !finished) {
      CHECK_FALSE(here.sync(here.git, false, true).succeeded());
      CHECK(here.head() == before);
      CHECK(here.differences() == 0);
    }
    if (save) {
      here.add("77777777-7777-4777-8777-777777777777", "New");
      CHECK(here.contents().count("Clash (conflicted copy)") == 0);
    }
    const auto result = here.sync(here.git, true, false);
    INFO(result.pull.error_message.value_or(""));
    REQUIRE(result.succeeded());
    devices.check_settled(save);
    // Nothing the pull committed was taken for another program's, which would be kept on a branch.
    if (!save) CHECK(local_branches(here.root) == 1);
  }
  CHECK(stops > 10);
}

} // namespace

TEST_CASE("A pull that stops anywhere loses nothing", "[sync][interrupted]") {
  stop_everywhere(false, First::Pull);
}

TEST_CASE("An encrypted pull that stops anywhere loses nothing", "[sync][interrupted]") {
  stop_everywhere(true, First::Pull);
}

TEST_CASE(
    "A pull with Windows line endings that stops anywhere loses nothing",
    "[sync][interrupted]"
) {
  stop_everywhere(false, First::Pull, true);
}

TEST_CASE("A push after a pull that stopped sends nothing unsettled", "[sync][interrupted]") {
  stop_everywhere(false, First::Push);
}

TEST_CASE("A card saved after a pull that stopped is kept", "[sync][interrupted]") {
  stop_everywhere(false, First::Save);
}

TEST_CASE("A recovered project's first pull can stop anywhere", "[sync][interrupted]") {
  std::optional<std::multimap<std::string, std::string>> expected;
  // Without a stop first, to compare with.
  for (int stop = 1000; stop != 0; stop = stop == 1000 ? 1 : stop + 1) {
    CAPTURE(stop);
    TwoDevices devices(false, false);
    auto& here = devices.here;
    // A history of its own, as an imported recovery file starts one.
    here.close_git();
    fs::remove_all(here.root / ".git");
    fs::remove_all(here.root / "resources");
    for (const auto* id : {kMerged, kTrashedThere, kTrashedHere, kOnlyHere})
      fs::remove(here.root / holder::core::card_rel_path(id));
    here.git.open_or_init(here.root);
    git_repository* repo = nullptr;
    git_index* index = nullptr;
    REQUIRE(git_repository_open(&repo, here.root.string().c_str()) == 0);
    REQUIRE(git_repository_index(&index, repo) == 0);
    REQUIRE(git_index_add_all(index, nullptr, 0, nullptr, nullptr) == 0);
    REQUIRE(git_index_write(index) == 0);
    git_index_free(index);
    git_repository_free(repo);
    here.git.open_or_init(here.root);
    here.git.commit("Import");
    here.cards().update_content(kClash, "mine\n", std::nullopt, 4);
    std::ofstream(here.root / holder::project::kPendingRecoveryPath).close();

    StoppingGit stopping(stop);
    const bool finished = here.sync(stopping, true, false).succeeded();
    const auto result = here.sync(here.git, true, false);
    INFO(result.pull.error_message.value_or(""));
    REQUIRE(result.succeeded());
    if (!expected) expected = here.contents();
    CHECK(here.contents() == *expected);
    CHECK(here.contents().count("Clash (conflicted copy)") == 1);
    CHECK(here.differences() == 0);
    if (finished && stop != 1000) break;
  }
}

TEST_CASE("Undoing an interrupted pull can itself be interrupted", "[sync][interrupted]") {
  TwoDevices devices(false);
  auto& here = devices.here;
  const auto before = here.head();
  StoppingGit stopping(1000);
  // As if it stopped once everything was settled, just before saying so.
  const auto git_dir = here.root / ".git";
  REQUIRE(here.sync(stopping, true, false).succeeded());
  const auto after = here.head();
  const auto remote = devices.there.head();
  std::ofstream(git_dir / "holder-pull")
      << R"({"version":1,"branch":"refs/heads/)" + git_branch(here.root) + R"(","local":")" +
             before + R"(","remote":")" + remote + R"(","fast_forward":false,"undone":false})";
  REQUIRE(holder::git::pull_interrupted(here.root));

  SECTION("before anything is undone") {}
  SECTION("with the files undone, and the pull's versions still staged") {
    check_out_files(here.root, before);
  }
  SECTION("with everything undone but not noted") { move_branch(here.root, before); }
  holder::git::undo_interrupted_pull(here.root);
  CHECK(here.head() == before);
  CHECK(here.differences() == 0);
  CHECK_FALSE(fs::exists(git_dir / "holder-interrupted-pull"));
  // Still to be indexed.
  CHECK(holder::git::pull_interrupted(here.root));
  REQUIRE(here.sync(here.git, true, false).succeeded());
  CHECK(here.head() != after);
  devices.check_settled();
}

TEST_CASE("What another program commits after an interrupted pull is kept", "[sync][interrupted]") {
  TwoDevices devices(false);
  auto& here = devices.here;
  StoppingGit stopping(1);
  CHECK_FALSE(here.sync(stopping, true, false).succeeded());
  {
    holder::git::GitRepo other;
    other.open_or_init(here.root);
    other.write_file("notes.txt", "from another program");
    other.stage_path("notes.txt");
    other.commit("Keep my notes");
  }
  const auto theirs = here.head();
  const auto result = here.sync(here.git, true, false);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  devices.check_settled();
  CHECK_FALSE(fs::exists(here.root / "notes.txt"));
  CHECK(resolve(here.root, "holder/after-interrupted-pull") == theirs);
}

TEST_CASE("A fast-forward stopped halfway starts again", "[sync][interrupted]") {
  const bool crlf = GENERATE(false, true);
  CAPTURE(crlf);
  TwoDevices devices(false, false, crlf);
  auto& here = devices.here;
  auto& there = devices.there;
  const auto before = here.head();
  const auto after = there.head();
  const auto merged = holder::core::card_rel_path(kMerged);
  const auto clash = holder::core::card_rel_path(kClash);
  const auto only_here = holder::core::card_rel_path(kOnlyHere);
  here.git.fetch_remote("origin");
  std::ofstream(here.root / ".git" / "holder-pull")
      << R"({"version":1,"branch":"refs/heads/)" + git_branch(here.root) + R"(","local":")" +
             before + R"(","remote":")" + after + R"(","fast_forward":true,"undone":false})";
  const auto written = [&](const fs::path& path) {
    const auto text = there.git.read_blob_at(after, path).value();
    return crlf ? windows_lines(text) : text;
  };
  write(here.root / merged, written(merged));
  write(here.root / clash, written(clash).substr(0, GENERATE(0, 9)));
  fs::remove(here.root / holder::core::card_rel_path(kTrashedThere));

  SECTION("and everything arrives") {
    REQUIRE(here.sync(here.git, true, false).succeeded());
    CHECK(here.head() == after);
    CHECK(here.contents() == there.contents());
    CHECK(here.differences() == 0);
  }
  SECTION("and leaves other changes to files alone") {
    std::ofstream(here.root / only_here, std::ios::app) << "by hand\n";
    write(here.root / clash, "by hand\n");
    holder::git::undo_interrupted_pull(here.root);
    CHECK(read(here.root / merged) == here.git.read_blob_at(before, merged));
    CHECK(fs::exists(here.root / holder::core::card_rel_path(kTrashedThere)));
    CHECK(read(here.root / clash) == "by hand\n");
    CHECK(read(here.root / only_here).ends_with("by hand\n"));
  }
  CHECK_FALSE(fs::exists(here.root / ".git" / "holder-interrupted-pull"));
}

TEST_CASE("A first download that stops partway starts again", "[sync][interrupted]") {
  const bool crlf = GENERATE(false, true);
  CAPTURE(crlf);
  TwoDevices devices(false, false);
  auto& here = devices.here;
  auto& there = devices.there;
  const auto after = there.head();
  here.close_git();
  fs::remove_all(here.root);
  if (crlf) here.use_windows_lines();
  here.git.open_or_init(here.root);
  here.git.set_remote("origin", there.root.string());
  here.git.fetch_remote("origin");
  std::ofstream(here.root / ".git" / "holder-pull")
      << R"({"version":1,"branch":null,"local":null,"remote":")" + after +
             R"(","fast_forward":true,"undone":false})";
  const auto mine = here.root / "notes.txt";
  std::ofstream(mine) << "mine";

  SECTION("with some files written") {
    for (const auto* id : {kMerged, kClash}) {
      const auto path = holder::core::card_rel_path(id);
      const auto text = there.git.read_blob_at(after, path).value();
      const auto whole = crlf ? windows_lines(text) : text;
      fs::create_directories((here.root / path).parent_path());
      write(here.root / path, id == kClash ? whole.substr(0, 9) : whole);
    }
  }
  SECTION("with everything staged") {
    Opened git(here.root);
    git.find(after);
    git_checkout_options options{};
    git_checkout_options_init(&options, GIT_CHECKOUT_OPTIONS_VERSION);
    options.checkout_strategy = GIT_CHECKOUT_FORCE;
    REQUIRE(git_checkout_tree(git.repo, git.commit, &options) == 0);
  }
  const auto result = here.sync(here.git, true, false);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  CHECK(here.head() == after);
  CHECK(here.contents() == there.contents());
  CHECK(read(mine) == "mine");
  CHECK(here.differences() == 1);
  CHECK_FALSE(holder::git::pull_interrupted(here.root));
}

TEST_CASE("Files added after an interrupted pull stay", "[sync][interrupted]") {
  TwoDevices devices(false);
  auto& here = devices.here;
  StoppingGit stopping(1);
  CHECK_FALSE(here.sync(stopping, true, false).succeeded());
  const auto untouched = here.root / ".holder" / "README.md";
  REQUIRE(fs::is_regular_file(untouched));
  // As a kill leaves behind while a file is being written.
  const auto unfinished = (here.root / holder::core::card_rel_path(kClash)).parent_path() /
                          ".holder-write-1";
  std::ofstream(unfinished) << "half";
  const auto touched = holder::core::card_rel_path(kClash);
  std::ofstream(here.root / "notes.txt") << "mine";
  // Only the first is where the pull had been writing.
  std::ofstream(here.root / touched) << "by hand";
  std::ofstream(untouched) << "by hand";
#ifndef _WIN32
  fs::create_symlink("notes.txt", here.root / "link");
  const auto merged = holder::core::card_rel_path(kMerged);
  fs::remove(here.root / merged);
  std::ofstream(devices.dir / "outside") << "outside";
  fs::create_symlink(devices.dir / "outside", here.root / merged);
#endif
  holder::git::undo_interrupted_pull(here.root);
  CHECK(read(here.root / "notes.txt") == "mine");
  CHECK(read(untouched) == "by hand");
  CHECK_FALSE(fs::exists(unfinished));
  const auto aside = here.root / ".git" / "holder-interrupted-pull";
  CHECK(read(aside / touched) == "by hand");
  CHECK(read(here.root / touched).find("mine") != std::string::npos);
#ifndef _WIN32
  CHECK(fs::is_symlink(here.root / "link"));
  CHECK(fs::read_symlink(aside / merged) == devices.dir / "outside");
  CHECK(read(devices.dir / "outside") == "outside");
  CHECK(fs::is_regular_file(fs::symlink_status(here.root / merged)));
#endif
}

TEST_CASE("A damaged note doesn't stop the project being used", "[sync][interrupted]") {
  TwoDevices devices(false);
  auto& here = devices.here;
  for (const auto* text : {"", R"({"version":1,"loc)", "[]", R"({"version":1,"local":7})"}) {
    CAPTURE(text);
    std::ofstream(here.root / ".git" / "holder-pull") << text;
    here.cards().update_content(kOnlyHere, "mine\n", std::nullopt, 5);
    CHECK_FALSE(holder::git::pull_interrupted(here.root));
    CHECK(read(here.root / ".git" / "holder-pull.damaged") == text);
  }
  REQUIRE(here.sync(here.git, true, false).succeeded());
  devices.check_settled();
}

TEST_CASE("A pull that a local file blocks isn't an interrupted one", "[sync][interrupted]") {
  TwoDevices devices(false, false);
  auto& here = devices.here;
  const auto card = here.root / holder::core::card_rel_path(kMerged);
  write(card, "by hand\n");
  CHECK_FALSE(here.sync(here.git, true, false).succeeded());
  CHECK_FALSE(holder::git::pull_interrupted(here.root));
  CHECK(read(card) == "by hand\n");
}

// Written by hand, so that nothing has used libgit2 yet when the pull is looked for.
TEST_CASE("An interrupted pull is found first thing when .git is a file", "[sync][interrupted]") {
  const auto dir = holder::test::make_temp_dir();
  fs::create_directories(dir / "project");
  fs::create_directories(dir / "repository" / "objects");
  fs::create_directories(dir / "repository" / "refs");
  write(dir / "repository" / "HEAD", "ref: refs/heads/main\n");
  write(dir / "repository" / "config", "[core]\n\trepositoryformatversion = 0\n\tbare = false\n");
  write(dir / "project" / ".git", "gitdir: ../repository\n");

  CHECK_FALSE(holder::git::pull_interrupted(dir / "project"));
  write(dir / "repository" / "holder-pull", "{}");
  CHECK(holder::git::pull_interrupted(dir / "project"));
}
