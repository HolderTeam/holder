#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "card/CardFrontMatter.h"
#include "card/CardHierarchy.h"
#include "card/CardMutation.h"
#include "card/CardPaths.h"
#include "card/CardStore.h"
#include "card/LinkRepo.h"
#include "core_test_helpers.h"
#include "model/CardFileError.h"
#include "model/ConflictError.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/Rebuilder.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <future>
#include <map>
#include <thread>

namespace {
const std::string ancestor_id = "00000000-0000-4000-8000-000000000001";
const std::string before_id = "00000000-0000-4000-8000-000000000002";
const std::string parent_id = "00000000-0000-4000-8000-000000000003";
const std::string after_id = "00000000-0000-4000-8000-000000000004";
const std::string child_z_id = "00000000-0000-4000-8000-000000000005";
const std::string child_a_id = "00000000-0000-4000-8000-000000000006";
const std::string child_b_id = "00000000-0000-4000-8000-000000000007";
const std::string grandchild_id = "00000000-0000-4000-8000-000000000008";
const std::string old_trash_id = "00000000-0000-4000-8000-000000000009";
const std::string child1_id = "00000000-0000-4000-8000-000000000010";
const std::string child2_id = "00000000-0000-4000-8000-000000000011";
const std::string child_id = "00000000-0000-4000-8000-000000000012";
const std::string new_child_id = "00000000-0000-4000-8000-000000000013";
const std::string missing_id = "00000000-0000-4000-8000-000000000014";
class ShortWriteFs final : public holder::core::Fs {
 public:
  holder::core::RealFs real;
  std::filesystem::path truncate_path;
  std::filesystem::path unavailable_path;
  mutable int existence_checks = 0;
  mutable int truncated_writes = 0;
  bool exists(const std::filesystem::path& p) const override {
    if (p == unavailable_path && ++existence_checks == 2) return false;
    return real.exists(p);
  }
  void create_directories(const std::filesystem::path& p) const override {
    real.create_directories(p);
  }
  void rename(const std::filesystem::path& a, const std::filesystem::path& b) const override {
    real.rename(a, b);
  }
  void remove(const std::filesystem::path& p) const override { real.remove(p); }
  long long last_write_time_seconds(const std::filesystem::path& p) const override {
    return real.last_write_time_seconds(p);
  }
  std::string read_file(const std::filesystem::path& p) const override { return real.read_file(p); }
  void write_file(const std::filesystem::path& p, const std::string& bytes) const override {
    // libgit2 may canonicalize /var to /private/var or expand Windows short paths.
    // The journal temporary does not exist yet, so compare the existing parents.
    std::error_code error;
    const bool truncate =
        !truncate_path.empty() && p.filename() == truncate_path.filename() &&
        std::filesystem::equivalent(p.parent_path(), truncate_path.parent_path(), error);
    if (truncate) ++truncated_writes;
    real.write_file(p, truncate ? bytes.substr(0, bytes.size() / 2) : bytes);
  }
};
class FaultGit final : public holder::git::GitOps {
 public:
  holder::git::RealGitOps real;
  int writes_until_failure = 0;
  bool fail_stage = false;
  bool fail_commit = false;
  bool fail_after_commit = false;
  std::optional<std::filesystem::path> short_write_path;
  void open_or_init(const std::filesystem::path& p) override { real.open_or_init(p); }
  void write_file(const std::filesystem::path& p, const std::string& bytes) override {
    if (writes_until_failure && --writes_until_failure == 0)
      throw std::runtime_error("injected write failure");
    real.write_file(
        p,
        short_write_path && p == *short_write_path ? bytes.substr(0, bytes.size() / 2) : bytes
    );
  }
  void stage_path(const std::filesystem::path& p) override {
    if (fail_stage) throw std::runtime_error("injected stage failure");
    real.stage_path(p);
  }
  void remove_path(const std::filesystem::path& p) override { real.remove_path(p); }
  void commit(const std::string& message) override {
    if (fail_commit) throw std::runtime_error("injected commit failure");
    real.commit(message);
    if (fail_after_commit) throw std::runtime_error("injected post-commit failure");
  }
  void set_remote(const std::string& n, const std::string& u) override { real.set_remote(n, u); }
  void remove_remote(const std::string& n) override { real.remove_remote(n); }
  void pull_remote_ff_only(const std::string& n) override { real.pull_remote_ff_only(n); }
  holder::git::RemoteProbeResult probe_remote(const std::string& n) override {
    return real.probe_remote(n);
  }
  holder::git::PushResult push_branch(const std::string& n, const std::string& b, bool u) override {
    return real.push_branch(n, b, u);
  }
  std::optional<std::string> read_blob(const std::string& oid) override {
    return real.read_blob(oid);
  }
  void keep_blob(const std::string& bytes) override { real.keep_blob(bytes); }
  std::filesystem::path repo_dir() const override { return real.repo_dir(); }
};

struct Fixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  FaultGit git;
  holder::card::CardStore store{db, &fts, nullptr, &git};
  holder::card::CardRepo cards{db};
  holder::model::Project project;
  holder::core::RealFs fs;
  Fixture() {
    project.project_id = "project-lifecycle";
    project.name = "Lifecycle";
    project.root_path = (dir / "repo").string();
    project.privacy_mode = "plain";
    project.created_at = project.updated_at = 1;
    holder::project::ProjectRepo(db).create(project);
  }
  void add(
      const std::string& id,
      std::optional<std::string> parent = {},
      double key = 1.0,
      const std::string& title = ""
  ) {
    holder::model::Card card;
    card.card_id = id;
    card.project_id = project.project_id;
    card.title = title.empty() ? id : title;
    card.parent_card_id = parent;
    card.created_at = card.updated_at = 1;
    store.create(card, "body " + id + "\n#keep\n", key);
  }
  std::string bytes(const std::string& id, bool trash = false) {
    return fs.read_file(
        std::filesystem::path(project.root_path) /
        (trash ? holder::core::card_trash_rel_path(id) : holder::core::card_rel_path(id))
    );
  }
  std::vector<std::string> order(std::optional<std::string> parent = {}) {
    auto all = parent ? cards.list_children(project.project_id, *parent)
                      : cards.list_roots(project.project_id);
    all.erase(
        std::remove_if(
            all.begin(),
            all.end(),
            [](const auto& c) {
              return c.deleted_at.has_value();
            }
        ),
        all.end()
    );
    std::sort(all.begin(), all.end(), holder::card::card_tree_less);
    std::vector<std::string> result;
    for (const auto& c : all)
      result.push_back(c.card_id);
    return result;
  }
  std::string head() {
    holder::git::GitRepo repo;
    repo.open_existing(project.root_path);
    return *repo.head_oid();
  }
  void rebuild() { holder::store::Rebuilder(db, &fts).rebuild_project(project); }
};
} // namespace

TEST_CASE("Card appends re-space large sibling keys and survive a rebuild", "[cardstore]") {
  Fixture f;
  constexpr double large_key = 9007199255137756.0;
  const auto& first = before_id;
  const auto& last = after_id;
  const auto& appended = new_child_id;
  std::optional<std::string> parent;
  std::vector<std::string> expected{first, last, appended};
  std::function<void()> append;

  SECTION("creation without a key") {
    append = [&f, last, appended] {
      auto card = *f.cards.get(last);
      card.card_id = appended;
      card.title = appended;
      card.rel_path.clear();
      f.store.create(card, "new body");
    };
  }
  SECTION("reparenting without a key") {
    f.add(parent_id);
    parent = parent_id;
    f.add(appended);
    append = [&f, &parent, appended] {
      f.store.move(appended, true, parent, std::nullopt, 10);
    };
  }
  SECTION("batch import with a key and then without one") {
    expected.insert(expected.end() - 1, "batch-sibling");
    append = [&f, appended] {
      holder::card::BatchCardInput earlier;
      earlier.card_id = earlier.title = "batch-sibling";
      earlier.content = "earlier body";
      earlier.sort_key = large_key + 4.0;
      earlier.created_at = earlier.updated_at = 3;
      auto later = earlier;
      later.card_id = later.title = appended;
      later.sort_key.reset();
      f.store.create_batch(
          f.project.project_id,
          {earlier, later},
          [] {
            return "new-milestone-id";
          },
          "Import cards"
      );
    };
  }

  f.add(first, parent, 0.0);
  f.add(last, parent, large_key);
  const auto head = f.head();
  const auto original = f.bytes(last);
  f.git.fail_after_commit = true;
  REQUIRE_THROWS_WITH(append(), "injected post-commit failure");
  f.git.fail_after_commit = false;
  CHECK(f.head() == head);
  CHECK(f.order(parent) == std::vector<std::string>{first, last});
  CHECK(f.bytes(last) == original);
  REQUIRE(f.cards.get(last)->sort_key == large_key);

  append();
  const auto check_order = [&] {
    std::vector<std::string> titles;
    const auto ids = f.order(parent);
    REQUIRE(ids.size() == expected.size());
    for (const auto& id : ids)
      titles.push_back(f.cards.get(id)->title);
    CHECK(titles == expected);
    const auto newest = f.cards.get(ids.back());
    REQUIRE(newest);
    CHECK(std::isfinite(newest->sort_key));
    for (auto it = ids.begin(); it != ids.end() - 1; ++it)
      CHECK(f.cards.get(*it)->sort_key < newest->sort_key);
    CHECK(f.cards.get(last)->updated_at == 1);
  };
  check_order();
  f.rebuild();
  check_order();
}

TEST_CASE(
    "Interrupted mutation recovery preserves a later uncommitted edit",
    "[cardstore][broad-journal-later-edit]"
) {
  Fixture f;
  f.add(parent_id);
  const auto root = std::filesystem::path(f.project.root_path);
  const auto relative = holder::core::card_rel_path(parent_id);
  {
    holder::card::CardMutation mutation(f.fs, root, {relative}, {{relative, "interrupted bytes"}});
    mutation.begin();
    f.fs.write_file(root / relative, "interrupted bytes");
  }
  f.git.real.write_file("unrelated.txt", "later committed work");
  f.git.real.stage_path("unrelated.txt");
  f.git.real.commit("Another writer commits");
  const auto later_head = f.head();
  f.fs.write_file(root / relative, "newer uncommitted bytes");
  holder::card::CardMutation::recover_files(f.fs, root);
  CHECK(f.bytes(parent_id) == "newer uncommitted bytes");
  CHECK(f.head() == later_head);
  CHECK(f.fs.read_file(root / "unrelated.txt") == "later committed work");
  CHECK(holder::card::CardMutation::pending(root));
  holder::card::CardMutation::finish_recovery(f.fs, root);
  CHECK_FALSE(holder::card::CardMutation::pending(root));
}

TEST_CASE(
    "Lifecycle writes reject conflicting files and roll back incomplete writes",
    "[cardstore][broad-lifecycle-guards]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  const auto root = std::filesystem::path(f.project.root_path);
  const auto original = f.bytes(parent_id);
  const auto original_child = f.bytes(child_id);
  const auto head = f.head();
  const auto trash = holder::core::card_trash_rel_path(parent_id);
  SECTION("destination already exists") {
    f.fs.create_directories((root / trash).parent_path());
    f.fs.write_file(root / trash, "unrelated trash bytes");
    REQUIRE_THROWS_WITH(
        f.store.trash(parent_id, 10),
        Catch::Matchers::ContainsSubstring("destination card file already exists")
    );
    CHECK(f.fs.read_file(root / trash) == "unrelated trash bytes");
  }
  SECTION("a placement card has an inconsistent path") {
    f.db.exec("UPDATE cards SET rel_path='cards/wrong.md' WHERE card_id='" + child_id + "';");
    REQUIRE_THROWS_WITH(
        f.store.trash(parent_id, 10),
        Catch::Matchers::ContainsSubstring("card rel_path does not match card_id")
    );
  }
  SECTION("an incomplete lifecycle write is compensated") {
    f.git.short_write_path = trash;
    REQUIRE_THROWS_WITH(
        f.store.trash(parent_id, 10),
        Catch::Matchers::ContainsSubstring("incomplete card lifecycle write")
    );
    CHECK_FALSE(f.fs.exists(root / trash));
  }
  SECTION("the source becomes unavailable after planning") {
    ShortWriteFs fs;
    fs.unavailable_path = root / holder::core::card_rel_path(parent_id);
    holder::card::CardStore store(f.db, &f.fts, &fs, &f.git);
    REQUIRE_THROWS_WITH(
        store.trash(parent_id, 10),
        Catch::Matchers::ContainsSubstring("card content missing")
    );
    CHECK(fs.existence_checks == 2);
  }
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.bytes(child_id) == original_child);
  CHECK(f.head() == head);
  REQUIRE(f.cards.get(parent_id).has_value());
  CHECK_FALSE(f.cards.get(parent_id)->deleted_at.has_value());
  CHECK(f.cards.get(child_id)->parent_card_id == parent_id);
  CHECK_FALSE(holder::card::CardMutation::pending(root));
}

TEST_CASE(
    "Reconstruction requires the caller's transaction before changing projections",
    "[cardstore][broad-rebuild-transaction]"
) {
  Fixture f;
  f.add(parent_id);
  const auto head = f.head();
  REQUIRE_THROWS_WITH(
      holder::store::Rebuilder(f.db, &f.fts).rebuild_project_in_transaction(f.project),
      Catch::Matchers::ContainsSubstring("project reconstruction requires an active transaction")
  );
  CHECK(f.cards.get(parent_id).has_value());
  CHECK(f.head() == head);
  {
    holder::platform::Tx transaction(f.db);
    const auto stats =
        holder::store::Rebuilder(f.db, &f.fts).rebuild_project_in_transaction(f.project);
    CHECK(stats.cards == 1);
    transaction.commit();
  }
  CHECK(f.cards.get(parent_id).has_value());
}

TEST_CASE(
    "A card mutation journal recovers files without a Git repository",
    "[cardstore][journal-boundaries]"
) {
  const auto root = holder::test::make_temp_dir();
  holder::core::RealFs fs;
  fs.create_directories(root / "cards");
  fs.write_file(root / "cards/original.md", "original bytes");
  {
    holder::card::CardMutation mutation(
        fs,
        root,
        {"cards/original.md", "cards/new.md"},
        {{"cards/original.md", std::nullopt}, {"cards/new.md", "new bytes"}}
    );
    mutation.begin();
    fs.remove(root / "cards/original.md");
    fs.write_file(root / "cards/new.md", "new bytes");
    // Deliberately leave the journal as an interrupted writer would.
  }
  REQUIRE(holder::card::CardMutation::pending(root));
  holder::card::CardMutation::recover_files(fs, root);
  CHECK(fs.read_file(root / "cards/original.md") == "original bytes");
  CHECK_FALSE(fs.exists(root / "cards/new.md"));
  CHECK(holder::card::CardMutation::pending(root));
  holder::card::CardMutation::finish_recovery(fs, root);
  CHECK_FALSE(holder::card::CardMutation::pending(root));
  CHECK_FALSE(fs.exists(root / ".git"));
}

TEST_CASE(
    "Mutation preparation preserves an invalid Git repository for explicit repair",
    "[cardstore][batch-journal-preparation]"
) {
  Fixture f;
  f.add(parent_id);
  const auto root = std::filesystem::path(f.project.root_path);
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  std::filesystem::path damaged;
  std::filesystem::path backup;
  SECTION("invalid Git directory pointer") {
    damaged = root / ".git";
    backup = root / ".git.saved";
    std::filesystem::rename(damaged, backup);
    std::ofstream(damaged) << "not a gitdir pointer\n";
  }
  SECTION("corrupt Git index") {
    damaged = root / ".git/index";
    backup = root / ".git/index.saved";
    std::filesystem::rename(damaged, backup);
    std::ofstream(damaged) << "not a Git index\n";
  }
  const auto corrupt = f.fs.read_file(damaged);
  REQUIRE_THROWS_WITH(
      holder::card::CardMutation(f.fs, root, {holder::core::card_rel_path(parent_id)}, {}),
      Catch::Matchers::ContainsSubstring("card mutation Git failure:")
  );
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.fs.read_file(damaged) == corrupt);
  REQUIRE(std::filesystem::remove(damaged));
  std::filesystem::rename(backup, damaged);
  CHECK(f.head() == head);
  CHECK_FALSE(holder::card::CardMutation::pending(root));
  REQUIRE_NOTHROW(
      holder::card::CardMutation(f.fs, root, {holder::core::card_rel_path(parent_id)}, {})
  );
}

TEST_CASE(
    "A pending mutation journal blocks a new mutation without replacing recovery evidence",
    "[cardstore][batch-journal-preparation]"
) {
  Fixture f;
  f.add(parent_id);
  const auto root = std::filesystem::path(f.project.root_path);
  const auto relative = holder::core::card_rel_path(parent_id);
  const auto journal = root / ".git/holder-card-mutation";
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  holder::card::CardMutation first(f.fs, root, {relative}, {{relative, "new bytes"}});
  first.begin();
  const auto saved = f.fs.read_file(journal);
  REQUIRE_THROWS_WITH(
      holder::card::CardMutation(f.fs, root, {relative}, {}),
      Catch::Matchers::ContainsSubstring("card mutation recovery required")
  );
  CHECK(f.fs.read_file(journal) == saved);
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.head() == head);
  first.rollback();
  CHECK_FALSE(holder::card::CardMutation::pending(root));
  REQUIRE_NOTHROW(holder::card::CardMutation(f.fs, root, {relative}, {}));
}

TEST_CASE(
    "Incomplete journal and recovery writes are detected and can be retried",
    "[cardstore][journal-boundaries]"
) {
  Fixture f;
  f.add(parent_id);
  const auto root = std::filesystem::path(f.project.root_path);
  const auto relative = holder::core::card_rel_path(parent_id);
  const auto path = root / relative;
  const auto journal = root / ".git/holder-card-mutation";
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  ShortWriteFs fs;
  SECTION("journal is not published if its temporary write is incomplete") {
    holder::card::CardMutation mutation(fs, root, {relative}, {{relative, "changed"}});
    fs.truncate_path = journal.parent_path() / "." / (journal.filename().string() + ".tmp");
    REQUIRE_THROWS_WITH(
        mutation.begin(),
        Catch::Matchers::ContainsSubstring("incomplete card recovery journal")
    );
    CHECK(fs.truncated_writes == 1);
    CHECK_FALSE(holder::card::CardMutation::pending(root));
    CHECK(f.bytes(parent_id) == original);
    fs.truncate_path.clear();
    mutation.begin();
    REQUIRE(holder::card::CardMutation::pending(root));
    mutation.rollback();
  }
  SECTION("a failed recovery retains its journal for another attempt") {
    {
      holder::card::CardMutation mutation(fs, root, {relative}, {{relative, "changed"}});
      mutation.begin();
      f.fs.write_file(path, "changed");
    }
    const auto saved = f.fs.read_file(journal);
    fs.truncate_path = path;
    REQUIRE_THROWS_WITH(
        holder::card::CardMutation::recover_files(fs, root),
        Catch::Matchers::ContainsSubstring("incomplete card recovery write")
    );
    CHECK(fs.truncated_writes == 1);
    CHECK(holder::card::CardMutation::pending(root));
    CHECK(f.fs.read_file(journal) == saved);
    fs.truncate_path.clear();
    holder::card::CardMutation::recover_files(fs, root);
    CHECK(f.bytes(parent_id) == original);
    holder::card::CardMutation::finish_recovery(fs, root);
  }
  CHECK_FALSE(holder::card::CardMutation::pending(root));
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.head() == head);
}

TEST_CASE(
    "An unsupported mutation journal is retained without changing files or Git",
    "[cardstore][journal-boundaries]"
) {
  Fixture f;
  f.add(parent_id);
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  const auto root = std::filesystem::path(f.project.root_path);
  const auto journal = root / ".git/holder-card-mutation";
  {
    holder::card::CardMutation mutation(f.fs, root, {holder::core::card_rel_path(parent_id)}, {});
    mutation.begin();
  }
  const auto raw = f.fs.read_file(journal);
  auto saved = nlohmann::json::from_msgpack(raw.begin(), raw.end());
  saved["version"] = 999;
  const auto encoded = nlohmann::json::to_msgpack(saved);
  const std::string unsupported(encoded.begin(), encoded.end());
  f.fs.write_file(journal, unsupported);
  REQUIRE_THROWS_WITH(
      holder::card::CardMutation::recover_files(f.fs, root),
      Catch::Matchers::ContainsSubstring("unsupported card mutation journal")
  );
  CHECK(f.fs.read_file(journal) == unsupported);
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.head() == head);
  // Restoring a supported version allows recovery to be retried.
  f.fs.write_file(journal, raw);
  REQUIRE_NOTHROW(holder::card::CardMutation::recover_files(f.fs, root));
  holder::card::CardMutation::finish_recovery(f.fs, root);
  CHECK_FALSE(holder::card::CardMutation::pending(root));
  CHECK(f.bytes(parent_id) == original);
}

TEST_CASE(
    "Mutation preparation rejects unsafe and unjournaled paths before writing",
    "[cardstore][journal-boundaries]"
) {
  Fixture f;
  f.add(parent_id);
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  std::string path;
  SECTION("parent traversal") { path = "cards/../outside.md"; }
  SECTION("absolute path") { path = (f.dir / "outside.md").string(); }
  SECTION("non-card path") { path = ".holder/project.json"; }
  SECTION("change absent from snapshot") { path = ""; }
  if (path.empty()) {
    REQUIRE_THROWS_WITH(
        holder::card::CardMutation(
            f.fs,
            f.project.root_path,
            {holder::core::card_rel_path(parent_id)},
            {{"cards/unsaved.md", "new bytes"}}
        ),
        Catch::Matchers::ContainsSubstring("unjournaled card change")
    );
  } else {
    REQUIRE_THROWS_WITH(
        holder::card::CardMutation(f.fs, f.project.root_path, {path}, {}),
        Catch::Matchers::ContainsSubstring("invalid card mutation recovery path")
    );
  }
  CHECK_FALSE(holder::card::CardMutation::pending(f.project.root_path));
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.head() == head);
}

TEST_CASE(
    "A lifecycle mutation refuses an unresolved Git index without discarding conflicts",
    "[cardstore][journal-boundaries]"
) {
  Fixture f;
  f.add(parent_id);
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, f.project.root_path.c_str()) == 0);
  const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(
      raw,
      git_repository_free
  );
  git_index* raw_index = nullptr;
  REQUIRE(git_repository_index(&raw_index, repo.get()) == 0);
  const std::unique_ptr<git_index, decltype(&git_index_free)> index(raw_index, git_index_free);
  const auto path = holder::core::card_rel_path(parent_id);
  const auto* entry = git_index_get_bypath(index.get(), path.c_str(), 0);
  REQUIRE(entry != nullptr);
  auto copied = *entry;
  copied.path = path.c_str();
  REQUIRE(git_index_conflict_add(index.get(), &copied, &copied, &copied) == 0);
  REQUIRE(git_index_write(index.get()) == 0);
  const auto index_path = std::filesystem::path(git_index_path(index.get()));
  const auto conflicted = f.fs.read_file(index_path);
  REQUIRE_THROWS_WITH(
      holder::card::CardMutation(f.fs, f.project.root_path, {path}, {}),
      Catch::Matchers::ContainsSubstring("resolve Git conflicts before changing card lifecycle")
  );
  CHECK_FALSE(holder::card::CardMutation::pending(f.project.root_path));
  CHECK(f.fs.read_file(index_path) == conflicted);
  CHECK(f.bytes(parent_id) == original);
  CHECK(f.head() == head);
  REQUIRE(git_index_conflict_cleanup(index.get()) == 0);
  REQUIRE(git_index_add_bypath(index.get(), path.c_str()) == 0);
  REQUIRE(git_index_write(index.get()) == 0);
  REQUIRE_NOTHROW(holder::card::CardMutation(f.fs, f.project.root_path, {path}, {}));
}

TEST_CASE(
    "Trash replaces root or nested parent with its ordered live children",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  std::optional<std::string> ancestor;
  SECTION("root") {}
  SECTION("nested") {
    f.add(ancestor_id);
    ancestor = ancestor_id;
  }
  f.add(before_id, ancestor, 1);
  f.add(parent_id, ancestor, 2);
  f.add(after_id, ancestor, 3);
  f.add(child_z_id, parent_id, 1, "Zulu");
  f.add(child_a_id, parent_id, 1, "alpha");
  f.add(child_b_id, parent_id, 1, "Alpha");
  f.add(grandchild_id, child_a_id);
  f.add(old_trash_id, parent_id);
  f.store.trash(old_trash_id, 5);
  const auto old_trash = f.bytes(old_trash_id, true);
  const auto grandchild = f.bytes(grandchild_id);
  const auto before_head = f.head();
  f.store.trash(parent_id, 10);
  // The children's sort keys tie, so they keep their order by card ID, whatever their titles.
  REQUIRE(
      f.order(ancestor) ==
      std::vector<std::string>{before_id, child_z_id, child_a_id, child_b_id, after_id}
  );
  REQUIRE(f.cards.get(child_a_id)->parent_card_id == ancestor);
  REQUIRE(f.cards.get(grandchild_id)->parent_card_id == child_a_id);
  REQUIRE(f.bytes(grandchild_id) == grandchild);
  REQUIRE(f.bytes(old_trash_id, true) == old_trash);
  holder::git::GitRepo history;
  history.open_existing(f.project.root_path);
  REQUIRE(history.commit_parent_oids(f.head()) == std::vector<std::string>{before_head});
  for (const auto& id : {child_a_id, child_b_id, child_z_id}) {
    const auto file = holder::core::parse_card_file(f.bytes(id));
    REQUIRE(file.card.parent_card_id == ancestor);
    REQUIRE(file.card.updated_at == 10);
    REQUIRE(file.body == "body " + std::string(id) + "\n#keep\n");
    REQUIRE_FALSE(holder::card::TagRepo(f.db).list_tags_for_card(f.project.project_id, id).empty());
  }
  f.rebuild();
  REQUIRE(
      f.order(ancestor) ==
      std::vector<std::string>{before_id, child_z_id, child_a_id, child_b_id, after_id}
  );
  f.store.restore(parent_id, 11);
  REQUIRE(f.cards.get(child_a_id)->parent_card_id == ancestor);
  REQUIRE(f.order(parent_id).empty());
}

TEST_CASE(
    "Trash rebalances dense sibling keys without changing relative order",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  const double left = 1e100;
  f.add(before_id, {}, left);
  f.add(parent_id, {}, left, "zz-parent");
  f.add(after_id, {}, std::nextafter(left, INFINITY));
  f.add(child1_id, parent_id, 1);
  f.add(child2_id, parent_id, 2);
  f.store.trash(parent_id, 20);
  REQUIRE(f.order() == std::vector<std::string>{before_id, child1_id, child2_id, after_id});
  REQUIRE(f.cards.get(before_id)->sort_key == 1);
  REQUIRE(f.cards.get(after_id)->sort_key == 4);
  f.rebuild();
  REQUIRE(f.order() == std::vector<std::string>{before_id, child1_id, child2_id, after_id});
}

TEST_CASE(
    "Restore chooses a reachable ancestor and never reclaims promoted children",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(ancestor_id);
  f.add(parent_id, ancestor_id);
  f.add(child_id, parent_id);
  f.store.trash(child_id, 5);
  f.store.trash(parent_id, 6);
  SECTION("nearest live ancestor") {
    f.store.restore(child_id, 7);
    REQUIRE(f.cards.get(child_id)->parent_card_id == ancestor_id);
    f.store.restore(parent_id, 8);
    REQUIRE(f.cards.get(child_id)->parent_card_id == ancestor_id);
  }
  SECTION("missing parent falls back to roots") {
    f.store.hard_delete(parent_id);
    f.store.restore(child_id, 7);
    REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
  }
  SECTION("no live ancestor falls back to roots") {
    f.store.trash(ancestor_id, 7);
    f.store.restore(child_id, 8);
    REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
  }
  f.rebuild();
  REQUIRE_FALSE(f.cards.get(child_id)->deleted_at);
}

TEST_CASE(
    "Historical lifecycle restore promotes current children and validates old parents",
    "[cardstore][lifecycle][history]"
) {
  Fixture f;
  f.add(ancestor_id);
  f.add(parent_id, ancestor_id);
  const auto live = f.head();
  f.store.trash(parent_id, 2);
  const auto trash = f.head();
  f.store.restore(parent_id, 3);
  f.add(child_id, parent_id);
  f.store.restore_version(parent_id, trash, 4);
  REQUIRE(f.cards.get(child_id)->parent_card_id == ancestor_id);
  REQUIRE(f.cards.get(parent_id)->deleted_at == 4);
  f.store.trash(ancestor_id, 5);
  f.store.restore_version(parent_id, live, 6);
  REQUIRE_FALSE(f.cards.get(parent_id)->parent_card_id);
  REQUIRE_FALSE(f.cards.get(parent_id)->deleted_at);
  REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
  f.rebuild();
  REQUIRE_FALSE(f.cards.get(parent_id)->parent_card_id);
}

TEST_CASE(
    "Lifecycle errors preserve files projections Git history and unrelated staged work",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  f.git.real.write_file("unrelated.txt", "staged version");
  f.git.real.stage_path("unrelated.txt");
  f.git.real.write_file("unrelated.txt", "working version");
  const auto parent = f.bytes(parent_id);
  const auto child = f.bytes(child_id);
  const auto index = f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index");
  const auto head = f.head();
  SECTION("child write fails after parent rename and write") { f.git.writes_until_failure = 2; }
  SECTION("staging fails") { f.git.fail_stage = true; }
  SECTION("commit fails") { f.git.fail_commit = true; }
  SECTION("failure after Git committed rolls back its reference") {
    f.git.fail_after_commit = true;
  }
  SECTION("SQLite rejects child placement") {
    f.db.exec(
        "CREATE TRIGGER reject_promotion BEFORE UPDATE ON cards WHEN OLD.card_id = '00000000-0000-4000-8000-000000000012' BEGIN SELECT RAISE(ABORT, 'injected SQL failure'); END;"
    );
  }
  SECTION("missing child fails preflight") {
    f.fs.remove(std::filesystem::path(f.project.root_path) / holder::core::card_rel_path(child_id));
  }
  REQUIRE_THROWS(f.store.trash(parent_id, 10));
  REQUIRE_FALSE(f.cards.get(parent_id)->deleted_at);
  REQUIRE(f.cards.get(child_id)->parent_card_id == parent_id);
  REQUIRE(f.bytes(parent_id) == parent);
  if (f.fs.exists(
          std::filesystem::path(f.project.root_path) / holder::core::card_rel_path(child_id)
      ))
    REQUIRE(f.bytes(child_id) == child);
  REQUIRE(f.head() == head);
  REQUIRE(f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index") == index);
  REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
}

TEST_CASE("Milestone mutations roll back file, index, and Git failures", "[cardstore][milestone]") {
  for (const std::string operation_name : {"add", "update", "remove"}) {
    for (const std::string failure : {"write", "stage", "sqlite", "commit", "post_commit"}) {
      INFO(operation_name << " / " << failure);
      Fixture f;
      f.add(parent_id);
      holder::model::Milestone base;
      base.milestone_id = "milestone-base";
      base.project_id = f.project.project_id;
      base.card_id = parent_id;
      base.dates = {holder::model::milestone_date_from_legacy("start", 10, false)};
      f.store.add_milestone(base, 2);
      const auto bytes = f.bytes(parent_id);
      const auto head = f.head();
      const auto index = f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index");
      const auto card_updated_at = f.cards.get(parent_id)->updated_at;

      if (failure == "write") f.git.writes_until_failure = 1;
      if (failure == "stage") f.git.fail_stage = true;
      if (failure == "sqlite") {
        f.db.exec(
            "CREATE TRIGGER reject_milestone BEFORE DELETE ON milestones BEGIN SELECT RAISE(ABORT, 'injected SQL failure'); END;"
        );
      }
      if (failure == "commit") f.git.fail_commit = true;
      if (failure == "post_commit") f.git.fail_after_commit = true;

      if (operation_name == "add") {
        auto second = base;
        second.milestone_id = "milestone-second";
        REQUIRE_THROWS(f.store.add_milestone(second, 3));
      } else if (operation_name == "update") {
        holder::card::MilestoneUpdate update;
        update.start_at = 20;
        REQUIRE_THROWS(
            f.store.update_milestone(f.project.project_id, parent_id, base.milestone_id, update, 3)
        );
      } else {
        REQUIRE_THROWS(
            f.store.remove_milestone(f.project.project_id, parent_id, base.milestone_id, 3)
        );
      }
      REQUIRE(f.bytes(parent_id) == bytes);
      REQUIRE(f.head() == head);
      REQUIRE(f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index") == index);
      REQUIRE(f.cards.get(parent_id)->updated_at == card_updated_at);
      auto milestones =
          holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id);
      REQUIRE(milestones.size() == 1);
      REQUIRE(milestones[0].milestone_id == base.milestone_id);
      REQUIRE(holder::model::milestone_epoch_for_role(milestones[0], "start") == 10);
      REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
      f.db.exec("DROP TRIGGER IF EXISTS reject_milestone;");
      f.rebuild();
      milestones = holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id);
      REQUIRE(milestones.size() == 1);
      REQUIRE(milestones[0].milestone_id == base.milestone_id);
    }
  }
}

TEST_CASE("Milestone add validates the live card and date roles", "[cardstore][milestone]") {
  Fixture f;
  f.add(parent_id);
  holder::model::Milestone milestone;
  milestone.project_id = f.project.project_id;
  milestone.card_id = parent_id;
  milestone.dates = {
      holder::model::milestone_date_from_legacy("start", 10, false),
      holder::model::milestone_date_from_legacy("", 9, false)
  };
  REQUIRE_THROWS_AS(f.store.add_milestone(milestone, 2), std::invalid_argument);
  REQUIRE(holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id).empty());

  milestone.dates[1].role = "end";
  milestone.project_id = "another-project";
  REQUIRE_THROWS(f.store.add_milestone(milestone, 2));
  milestone.project_id = f.project.project_id;
  const auto head = f.head();
  REQUIRE_FALSE(f.store.remove_milestone(f.project.project_id, parent_id, "missing", 2));
  REQUIRE(f.head() == head);

  const auto file = std::filesystem::path(f.project.root_path) /
                    holder::core::card_rel_path(parent_id);
  const auto bytes = f.bytes(parent_id);
  f.fs.remove(file);
  REQUIRE_THROWS_WITH(f.store.add_milestone(milestone, 2), "card content missing");
  REQUIRE(holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id).empty());
  f.fs.write_file(file, bytes);

  f.store.trash(parent_id, 3);
  REQUIRE_THROWS(f.store.add_milestone(milestone, 4));
  REQUIRE_THROWS(f.store.remove_milestone(f.project.project_id, parent_id, "missing", 4));
}

TEST_CASE("Encrypted milestone mutations rebuild from Git", "[cardstore][milestone][privacy]") {
  Fixture f;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (f.dir / "keystore").string());
  holder::project::ProjectRepo projects(f.db);
  f.db.exec(
      "UPDATE projects SET privacy_mode = 'encrypted_git' WHERE project_id = 'project-lifecycle'"
  );
  holder::privacy::ensure_encrypted_project_ready(
      f.git.real,
      projects,
      f.project.project_id,
      f.project.root_path,
      {},
      2,
      [] {
        return "milestone-key";
      }
  );
  f.project = *projects.get(f.project.project_id);
  f.add(parent_id);

  holder::model::Milestone milestone;
  milestone.project_id = f.project.project_id;
  milestone.card_id = parent_id;
  milestone.dates = {holder::model::milestone_date_from_legacy("start", 10, false)};
  milestone.description = "private deadline";
  const auto added = f.store.add_milestone(milestone, 3);
  REQUIRE(f.bytes(parent_id).find("private deadline") == std::string::npos);
  f.rebuild();
  auto milestones =
      holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id);
  REQUIRE(milestones.size() == 1);
  REQUIRE(milestones[0].milestone_id == added.milestone_id);
  REQUIRE(milestones[0].description == milestone.description);

  holder::card::MilestoneUpdate update;
  update.has_description = true;
  update.description = "changed private deadline";
  REQUIRE(f.store.update_milestone(f.project.project_id, parent_id, added.milestone_id, update, 4)
              .has_value());
  REQUIRE(f.bytes(parent_id).find("changed private deadline") == std::string::npos);
  REQUIRE(f.store.remove_milestone(f.project.project_id, parent_id, added.milestone_id, 5));
  f.rebuild();
  REQUIRE(holder::card::MilestoneRepo(f.db).list_for_card(f.project.project_id, parent_id).empty());
}

TEST_CASE(
    "Successful promotion commits only affected files and preserves the staged index",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  f.git.real.write_file("unrelated.txt", "staged version");
  f.git.real.stage_path("unrelated.txt");
  f.git.real.write_file("unrelated.txt", "working version");
  f.store.trash(parent_id, 10);
  holder::git::GitRepo history;
  history.open_existing(f.project.root_path);
  REQUIRE_FALSE(history.read_blob_at(f.head(), "unrelated.txt"));
  REQUIRE(
      f.fs.read_file(std::filesystem::path(f.project.root_path) / "unrelated.txt") ==
      "working version"
  );
  // Committing the remaining index must contain its staged bytes, not the worktree.
  f.git.real.commit("Commit unrelated staged work");
  REQUIRE(history.read_blob_at(f.head(), "unrelated.txt") == "staged version");
}

TEST_CASE(
    "Interrupted lifecycle journals settle by whether the operation's commit landed",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  const std::filesystem::path root = f.project.root_path;
  const auto original = f.bytes(parent_id);
  const auto head = f.head();
  const auto live_path = holder::core::card_rel_path(parent_id);
  const auto trash_path = holder::core::card_trash_rel_path(parent_id);
  const auto commit_trash = [&] {
    f.git.real.remove_path(live_path);
    f.git.real.stage_path(trash_path);
    f.git.real.commit("Interrupted lifecycle operation");
  };
  const auto commit_unrelated = [&] {
    f.git.real.write_file("unrelated.txt", "later work");
    f.git.real.stage_path("unrelated.txt");
    f.git.real.commit("Later unrelated work");
  };
  bool landed = false;
  {
    holder::card::CardMutation mutation(
        f.fs,
        f.project.root_path,
        {live_path, trash_path, holder::core::card_rel_path(child_id)},
        {{live_path, std::nullopt}, {trash_path, original}}
    );
    mutation.begin();
    f.fs.create_directories((root / trash_path).parent_path());
    f.fs.rename(root / live_path, root / trash_path);
    f.cards.soft_delete(parent_id, 10, 10);
    SECTION("interrupted before Git commit") {}
    SECTION("interrupted before Git commit, then another commit is made") {
      // The real operation never committed; only its own uncommitted bytes are undone.
      f.git.real.open_or_init(root);
      commit_unrelated();
    }
    SECTION("interrupted after Git commit") {
      f.git.real.open_or_init(root);
      commit_trash();
      landed = true;
    }
    SECTION("interrupted after Git commit, then another commit is made") {
      f.git.real.open_or_init(root);
      commit_trash();
      commit_unrelated();
      landed = true;
    }
    // Deliberately leave the durable journal, as abrupt termination would.
  }
  const auto head_after_interruption = f.head();
  REQUIRE(holder::card::CardMutation::pending(f.project.root_path));
  // Metadata reads stay plain SQLite lookups and do not trigger recovery.
  REQUIRE(f.store.get(parent_id)->deleted_at);
  REQUIRE(holder::card::CardMutation::pending(f.project.root_path));
  REQUIRE(f.store.get_content(*f.cards.get(child_id)) == "body " + child_id + "\n#keep\n");
  REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
  // Recovery never moves the branch.
  REQUIRE(f.head() == head_after_interruption);
  if (landed) {
    REQUIRE(f.cards.get(parent_id)->deleted_at);
    REQUIRE(f.bytes(parent_id, true) == original);
    REQUIRE_FALSE(f.fs.exists(root / live_path));
  } else {
    REQUIRE_FALSE(f.cards.get(parent_id)->deleted_at);
    REQUIRE(f.bytes(parent_id) == original);
    REQUIRE_FALSE(f.fs.exists(root / trash_path));
  }
  REQUIRE(f.cards.get(child_id)->parent_card_id == parent_id);
  f.rebuild();
  REQUIRE(static_cast<bool>(f.cards.get(parent_id)->deleted_at) == landed);
}

TEST_CASE("An interrupted Empty Trash is undone or kept as a whole", "[cardstore][lifecycle]") {
  Fixture f;
  f.add(before_id);
  const std::vector<std::string> ids{parent_id, child_id, after_id};
  for (const auto& id : ids) {
    f.add(id);
    f.store.trash(id, 5);
  }
  const std::filesystem::path root = f.project.root_path;
  // The journal must keep any bytes, not only text.
  const std::string binary("\0\x7f\x80\xff\n", 5);
  const auto first = holder::core::card_trash_rel_path(ids[0]);
  f.git.real.write_file(first, binary);
  f.git.real.stage_path(first);
  f.git.real.commit("Binary");

  std::vector<std::string> paths;
  std::map<std::string, std::optional<std::string>> changes;
  std::map<std::string, std::string> original;
  for (const auto& id : ids) {
    paths.push_back(holder::core::card_trash_rel_path(id));
    changes[paths.back()] = std::nullopt;
    original[paths.back()] = f.bytes(id, true);
  }
  bool landed = false;
  {
    holder::card::CardMutation mutation(f.fs, root, paths, changes);
    mutation.begin();
    const auto raw = f.fs.read_file(root / ".git/holder-card-mutation");
    const auto saved = nlohmann::json::from_msgpack(raw.begin(), raw.end());
    REQUIRE(saved["files"][first]["before"].is_binary());
    REQUIRE(saved["index"].is_binary());
    SECTION("while its files are being deleted") {
      f.fs.remove(root / paths[0]);
      f.fs.remove(root / paths[1]);
    }
    SECTION("after its commit") {
      for (const auto& path : paths)
        f.fs.remove(root / path);
      f.git.real.open_or_init(root);
      f.git.real.remove_paths({paths.begin(), paths.end()});
      f.git.real.commit("Empty Trash");
      landed = true;
    }
    // Deliberately leave the durable journal, as abrupt termination would.
  }
  const auto head = f.head();
  REQUIRE(f.store.get_content(*f.cards.get(before_id)));
  REQUIRE_FALSE(holder::card::CardMutation::pending(root));
  REQUIRE(f.head() == head);
  for (const auto& path : paths) {
    REQUIRE(f.fs.exists(root / path) != landed);
    if (!landed) REQUIRE(f.fs.read_file(root / path) == original[path]);
  }
}

TEST_CASE(
    "Rebuilding inside an import transaction does not consume a recovery journal",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  const std::filesystem::path root = f.project.root_path;
  const auto live_path = holder::core::card_rel_path(parent_id);
  const auto trash_path = holder::core::card_trash_rel_path(parent_id);
  const auto original = f.bytes(parent_id);
  {
    holder::card::CardMutation mutation(
        f.fs,
        f.project.root_path,
        {live_path, trash_path},
        {{live_path, std::nullopt}, {trash_path, original}}
    );
    mutation.begin();
    f.fs.create_directories((root / trash_path).parent_path());
    f.fs.rename(root / live_path, root / trash_path);
  }
  {
    holder::platform::Tx tx(f.db);
    holder::store::Rebuilder(f.db, &f.fts).rebuild_project_in_transaction(f.project);
    tx.commit();
  }
  // The caller owns recovery: files are untouched and the journal remains for it.
  REQUIRE(holder::card::CardMutation::pending(f.project.root_path));
  REQUIRE(f.fs.exists(root / trash_path));
  f.rebuild();
  REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
  REQUIRE(f.bytes(parent_id) == original);
  REQUIRE_FALSE(f.cards.get(parent_id)->deleted_at);
}

TEST_CASE(
    "Core create move and lifecycle reject invalid ancestor chains",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  REQUIRE_THROWS_WITH(f.store.move(parent_id, true, child_id, {}, 2), "move_would_create_cycle");
  f.store.trash(parent_id, 3);
  REQUIRE_THROWS_WITH(f.add(new_child_id, parent_id), "target_not_found");
  REQUIRE_THROWS_WITH(f.store.move(child_id, true, parent_id, {}, 4), "target_not_found");
  REQUIRE_THROWS_WITH(f.add(new_child_id, missing_id), "target_not_found");
  f.db.exec(
      "UPDATE cards SET parent_card_id = '00000000-0000-4000-8000-000000000012' WHERE card_id = '00000000-0000-4000-8000-000000000012'"
  );
  const auto head = f.head();
  REQUIRE_THROWS_WITH(f.store.trash(child_id, 5), "move_would_create_cycle");
  REQUIRE(f.head() == head);
}

TEST_CASE(
    "Encrypted promotion and restore rebuild with all children still reachable",
    "[cardstore][lifecycle][privacy]"
) {
  Fixture f;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (f.dir / "keystore").string());
  holder::project::ProjectRepo projects(f.db);
  f.db.exec(
      "UPDATE projects SET privacy_mode = 'encrypted_git' WHERE project_id = 'project-lifecycle'"
  );
  holder::privacy::ensure_encrypted_project_ready(
      f.git.real,
      projects,
      f.project.project_id,
      f.project.root_path,
      {},
      2,
      [] {
        return "lifecycle-key";
      }
  );
  f.project = *projects.get(f.project.project_id);
  f.add(parent_id);
  f.add(child_id, parent_id);
  f.store.trash(parent_id, 10);
  REQUIRE(f.bytes(parent_id, true).find("body parent") == std::string::npos);
  REQUIRE(f.bytes(child_id).find("body child") == std::string::npos);
  f.rebuild();
  REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
  f.store.restore(parent_id, 11);
  REQUIRE(f.store.get_content(*f.cards.get(child_id)) == "body " + child_id + "\n#keep\n");
  REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
}

TEST_CASE(
    "Create and move waiting behind trash validate the committed hierarchy",
    "[cardstore][lifecycle][concurrency]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id);
  std::promise<void> ready;
  auto ready_future = ready.get_future();
  std::future<std::string> worker;
  bool create = false;
  SECTION("create") { create = true; }
  SECTION("move") {}
  {
    auto lock = f.git.lock_operation(f.project.root_path);
    worker = std::async(std::launch::async, [&] {
      holder::platform::Db db;
      db.open(f.dir / "holder.db");
      holder::index::FtsIndexer fts(db);
      holder::card::CardStore store(db, &fts);
      ready.set_value();
      try {
        if (create) {
          holder::model::Card card;
          card.card_id = new_child_id;
          card.project_id = f.project.project_id;
          card.parent_card_id = parent_id;
          card.title = "new child";
          card.created_at = card.updated_at = 5;
          store.create(card, "body");
        } else {
          store.move(child_id, true, parent_id, {}, 5);
        }
        return std::string("unexpected success");
      } catch (const std::exception& ex) {
        return std::string(ex.what());
      }
    });
    ready_future.wait();
    // The worker can run only after the trash's whole project operation finishes.
    f.store.trash(parent_id, 4);
  }
  REQUIRE(worker.get() == "target_not_found");
  REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
  REQUIRE_FALSE(f.cards.get(new_child_id));
}

TEST_CASE(
    "Promotion preserves child links milestones content and search visibility",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  holder::card::LinkRepo links(f.db);
  holder::model::CardLink link;
  link.project_id = f.project.project_id;
  link.from_card_id = child_id;
  link.to_card_id = parent_id;
  link.to_type = "card";
  link.kind = "wiki";
  link.created_at = 2;
  links.upsert_links(f.project.project_id, child_id, {link});
  f.store.update_links(child_id, 2);
  holder::card::MilestoneRepo milestones(f.db);
  holder::model::Milestone milestone;
  milestone.milestone_id = "milestone-child";
  milestone.project_id = f.project.project_id;
  milestone.card_id = child_id;
  milestone.dates = {holder::model::milestone_date_from_legacy("start", 100, false)};
  milestone.created_at = milestone.updated_at = 2;
  milestones.replace_for_card(f.project.project_id, child_id, {milestone});
  f.store.update_milestones(child_id, 2);
  f.store.trash(parent_id, 3);
  for (int pass = 0; pass < 2; ++pass) {
    const auto outgoing = links.list_outgoing(f.project.project_id, child_id);
    REQUIRE(outgoing.size() == 1);
    REQUIRE(outgoing[0].to_card_id == parent_id);
    const auto dates = milestones.list_for_card(f.project.project_id, child_id);
    REQUIRE(dates.size() == 1);
    REQUIRE(dates[0].milestone_id == milestone.milestone_id);
    REQUIRE(dates[0].updated_at == 2);
    REQUIRE(
        holder::card::TagRepo(f.db).list_card_ids_with_tag(f.project.project_id, "keep") ==
        std::vector<std::string>{child_id}
    );
    REQUIRE(f.fts.search_cards(f.project.project_id, "body", 10, 0).size() == 1);
    f.rebuild();
  }
}

TEST_CASE(
    "Restore resolves a saved sort collision without reclaiming or reordering live children",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(parent_id, {}, 2);
  f.add(after_id, {}, 3);
  f.add(child_id, parent_id);
  f.store.trash(parent_id, 4);
  REQUIRE(f.cards.get(child_id)->sort_key == 2);
  f.store.restore(parent_id, 5);
  REQUIRE(f.order() == std::vector<std::string>{before_id, parent_id, child_id, after_id});
  REQUIRE(f.cards.get(parent_id)->sort_key > 1);
  REQUIRE(f.cards.get(parent_id)->sort_key < 2);
  REQUIRE(f.cards.get(child_id)->sort_key == 2);
  f.rebuild();
  REQUIRE(f.order() == std::vector<std::string>{before_id, parent_id, child_id, after_id});
}

TEST_CASE(
    "Lifecycle operations work in a rebuilt project whose Git repository has no commits",
    "[cardstore][lifecycle]"
) {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(parent_id, {}, 2);
  f.add(after_id, {}, 3);
  f.add(child_id, parent_id);
  const std::filesystem::path root = f.project.root_path;
  std::filesystem::remove_all(root / ".git");
  holder::git::GitRepo fresh;
  fresh.open_or_init(root);
  REQUIRE_FALSE(fresh.head_oid());
  f.rebuild();

  SECTION("trash promotes children in the first commit") {
    f.store.trash(parent_id, 10);
    REQUIRE(f.order() == std::vector<std::string>{before_id, child_id, after_id});
    REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
    holder::git::GitRepo history;
    history.open_existing(f.project.root_path);
    REQUIRE(history.commit_parent_oids(f.head()).empty());
    f.rebuild();
    REQUIRE(f.order() == std::vector<std::string>{before_id, child_id, after_id});
  }
  SECTION("a failed first commit leaves the branch unborn") {
    f.git.fail_commit = true;
    REQUIRE_THROWS_WITH(f.store.trash(parent_id, 10), "injected commit failure");
    REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
    holder::git::GitRepo history;
    history.open_existing(f.project.root_path);
    REQUIRE_FALSE(history.head_oid());
    REQUIRE_FALSE(f.cards.get(parent_id)->deleted_at);
    REQUIRE(f.cards.get(child_id)->parent_card_id == parent_id);
  }
  SECTION("an interrupted first commit is rolled back to an unborn branch") {
    f.git.fail_after_commit = true;
    REQUIRE_THROWS_WITH(f.store.trash(parent_id, 10), "injected post-commit failure");
    REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
    holder::git::GitRepo history;
    history.open_existing(f.project.root_path);
    REQUIRE_FALSE(history.head_oid());
    REQUIRE(f.cards.get(child_id)->parent_card_id == parent_id);
  }
  SECTION("a journal left before the first commit never discards another first commit") {
    const auto path = holder::core::card_rel_path(parent_id);
    const auto original = f.bytes(parent_id);
    {
      holder::card::CardMutation mutation(f.fs, f.project.root_path, {path}, {{path, "partial"}});
      mutation.begin();
      f.fs.write_file(root / path, "partial");
      // Deliberately leave the durable journal, as abrupt termination would.
    }
    f.git.real.open_or_init(root);
    f.git.real.write_file("unrelated.txt", "first");
    f.git.real.stage_path("unrelated.txt");
    f.git.real.commit("Unrelated first commit");
    const auto first = f.head();
    f.rebuild();
    REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
    REQUIRE(f.head() == first);
    REQUIRE(f.bytes(parent_id) == original);
    f.store.trash(parent_id, 10);
    REQUIRE(f.order() == std::vector<std::string>{before_id, child_id, after_id});
  }
  SECTION("a journal left after the first commit keeps that commit") {
    const auto path = holder::core::card_rel_path(child_id);
    const auto updated = f.bytes(child_id) + "\nupdated\n";
    {
      holder::card::CardMutation mutation(f.fs, f.project.root_path, {path}, {{path, updated}});
      mutation.begin();
      f.git.real.open_or_init(root);
      f.git.real.write_file(path, updated);
      f.git.real.stage_path(path);
      f.git.real.commit("Interrupted lifecycle operation");
      // Deliberately leave the durable journal, as abrupt termination would.
    }
    const auto first = f.head();
    f.rebuild();
    REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
    REQUIRE(f.head() == first);
    REQUIRE(f.bytes(child_id) == updated);
  }
}

TEST_CASE("Promotion re-spaces only the siblings around tied sort keys", "[cardstore][lifecycle]") {
  Fixture f;
  f.add(ancestor_id, {}, 1);
  f.add(child1_id, {}, 2);
  f.add(before_id, {}, 3, "a");
  f.add(parent_id, {}, 3, "b");
  f.add(after_id, {}, 3, "c");
  f.add(child2_id, {}, 5);
  f.add(grandchild_id, {}, 6);
  f.add(child_id, parent_id);
  f.store.trash(parent_id, 20);
  REQUIRE(
      f.order() ==
      std::vector<std::string>{
          ancestor_id,
          child1_id,
          before_id,
          child_id,
          after_id,
          child2_id,
          grandchild_id
      }
  );
  for (const auto& [id, key] : std::vector<std::pair<std::string, double>>{
           {ancestor_id, 1},
           {child1_id, 2},
           {child2_id, 5},
           {grandchild_id, 6}
       }) {
    REQUIRE(f.cards.get(id)->sort_key == key);
    REQUIRE(f.cards.get(id)->updated_at == 1);
  }
  f.rebuild();
  REQUIRE(f.order()[3] == child_id);
}

namespace {
holder::card::CardPlacementRequest move_request(
    holder::card::CardPlacementIntent intent,
    const std::string& target_card_id
) {
  holder::card::CardPlacementRequest request;
  request.intent = intent;
  request.target_card_id = target_card_id;
  return request;
}
} // namespace

TEST_CASE(
    "A move between tied siblings re-spaces only the tied run in one commit",
    "[cardstore][move]"
) {
  Fixture f;
  f.add(ancestor_id, {}, 1);
  f.add(before_id, {}, 5, "a");
  f.add(after_id, {}, 5, "z");
  f.add(child2_id, {}, 9);
  f.add(child_id, {}, 20);
  const auto before_head = f.head();
  const auto result = f.store.move_to(
      f.project.project_id,
      child_id,
      move_request(holder::card::CardPlacementIntent::After, before_id),
      30
  );
  REQUIRE(result.card.card_id == child_id);
  REQUIRE(
      f.order() == std::vector<std::string>{ancestor_id, before_id, child_id, after_id, child2_id}
  );
  // Only the tied run moves; the cards on either side keep their keys and updated_at.
  REQUIRE(f.cards.get(ancestor_id)->sort_key == 1);
  REQUIRE(f.cards.get(ancestor_id)->updated_at == 1);
  REQUIRE(f.cards.get(child2_id)->sort_key == 9);
  REQUIRE(f.cards.get(child2_id)->updated_at == 1);
  REQUIRE(f.cards.get(before_id)->updated_at == 30);
  REQUIRE(f.cards.get(after_id)->updated_at == 30);
  holder::git::GitRepo history;
  history.open_existing(f.project.root_path);
  REQUIRE(history.commit_parent_oids(f.head()) == std::vector<std::string>{before_head});
  for (const auto& id : {before_id, child_id, after_id}) {
    const auto file = holder::core::parse_card_file(f.bytes(id));
    REQUIRE(file.card.sort_key == f.cards.get(id)->sort_key);
    REQUIRE(file.body == "body " + std::string(id) + "\n#keep\n");
  }
  f.rebuild();
  REQUIRE(
      f.order() == std::vector<std::string>{ancestor_id, before_id, child_id, after_id, child2_id}
  );
}

TEST_CASE("Repeated moves into one gap keep the requested order", "[cardstore][move]") {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(child1_id, {}, 2);
  f.add(child2_id, {}, 3);
  f.add(after_id, {}, 4);
  // Alternately move two cards to just after the first, halving the gap each time until floating
  // point can no longer split it and the siblings must be re-spaced.
  for (int i = 0; i < 60; ++i) {
    const auto& moving = i % 2 == 0 ? child1_id : child2_id;
    const auto& other = i % 2 == 0 ? child2_id : child1_id;
    f.store.move_to(
        f.project.project_id,
        moving,
        move_request(holder::card::CardPlacementIntent::After, before_id),
        100 + i
    );
    REQUIRE(f.order() == std::vector<std::string>{before_id, moving, other, after_id});
  }
  f.rebuild();
  REQUIRE(f.order() == std::vector<std::string>{before_id, child2_id, child1_id, after_id});
}

TEST_CASE("A move that changes nothing writes nothing", "[cardstore][move]") {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(after_id, {}, 2);
  const auto head = f.head();
  const auto bytes = f.bytes(before_id);
  holder::card::CardPlacementRequest request;
  request.intent = holder::card::CardPlacementIntent::Left;
  const auto result = f.store.move_to(f.project.project_id, before_id, request, 10);
  REQUIRE(result.card.sort_key == 1);
  REQUIRE(result.card.updated_at == 1);
  REQUIRE(f.head() == head);
  REQUIRE(f.bytes(before_id) == bytes);
}

TEST_CASE("move_to reports missing and cross-project cards", "[cardstore][move]") {
  Fixture f;
  f.add(before_id);
  holder::card::CardPlacementRequest request;
  request.intent = holder::card::CardPlacementIntent::ToEnd;
  REQUIRE_THROWS_WITH(
      f.store.move_to(f.project.project_id, missing_id, request, 2),
      "card_not_found"
  );
  REQUIRE_THROWS_WITH(
      f.store.move_to("other-project", before_id, request, 2),
      "cross_project_move_forbidden"
  );
  f.store.trash(before_id, 3);
  REQUIRE_THROWS_WITH(
      f.store.move_to(f.project.project_id, before_id, request, 4),
      "card_not_found"
  );
}

TEST_CASE("A failed re-spacing move rolls back every affected card", "[cardstore][move]") {
  Fixture f;
  f.add(before_id, {}, 5, "a");
  f.add(after_id, {}, 5, "z");
  f.add(child_id, {}, 20);
  const auto head = f.head();
  const auto index = f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index");
  std::map<std::string, std::string> files;
  for (const auto& id : {before_id, after_id, child_id})
    files[id] = f.bytes(id);
  SECTION("a sibling write fails after the card's") { f.git.writes_until_failure = 2; }
  SECTION("commit fails") { f.git.fail_commit = true; }
  SECTION("failure after Git committed") { f.git.fail_after_commit = true; }
  REQUIRE_THROWS(f.store.move_to(
      f.project.project_id,
      child_id,
      move_request(holder::card::CardPlacementIntent::After, before_id),
      30
  ));
  for (const auto& id : {before_id, after_id}) {
    REQUIRE(f.cards.get(id)->sort_key == 5);
    REQUIRE(f.cards.get(id)->updated_at == 1);
  }
  REQUIRE(f.cards.get(child_id)->sort_key == 20);
  for (const auto& [id, bytes] : files)
    REQUIRE(f.bytes(id) == bytes);
  REQUIRE(f.head() == head);
  REQUIRE(f.fs.read_file(std::filesystem::path(f.project.root_path) / ".git/index") == index);
  REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
}

TEST_CASE("Encrypted re-spacing moves keep content encrypted", "[cardstore][move][privacy]") {
  Fixture f;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (f.dir / "keystore").string());
  holder::project::ProjectRepo projects(f.db);
  f.db.exec(
      "UPDATE projects SET privacy_mode = 'encrypted_git' WHERE project_id = 'project-lifecycle'"
  );
  holder::privacy::ensure_encrypted_project_ready(
      f.git.real,
      projects,
      f.project.project_id,
      f.project.root_path,
      {},
      2,
      [] {
        return "move-key";
      }
  );
  f.project = *projects.get(f.project.project_id);
  f.add(before_id, {}, 5, "a");
  f.add(after_id, {}, 5, "z");
  f.add(child_id, {}, 20);
  f.store.move_to(
      f.project.project_id,
      child_id,
      move_request(holder::card::CardPlacementIntent::Before, after_id),
      30
  );
  REQUIRE(f.order() == std::vector<std::string>{before_id, child_id, after_id});
  for (const auto& id : {before_id, child_id, after_id})
    REQUIRE(f.bytes(id).find("body ") == std::string::npos);
  f.rebuild();
  REQUIRE(f.order() == std::vector<std::string>{before_id, child_id, after_id});
  REQUIRE(f.store.get_content(*f.cards.get(after_id)) == "body " + after_id + "\n#keep\n");
}

namespace {
// What trash did before children were promoted: the card alone moves to Trash, in its file, Git
// and SQLite, and its live children keep pointing at it.
void legacy_trash(Fixture& f, const std::string& id, long long at) {
  const auto root = std::filesystem::path(f.project.root_path);
  auto parsed = holder::core::parse_card_file(f.bytes(id));
  auto card = *f.cards.get(id);
  card.deleted_at = at;
  card.updated_at = at;
  card.rel_path = holder::core::card_trash_rel_path(id);
  f.fs.create_directories((root / card.rel_path).parent_path());
  f.git.real.write_file(
      card.rel_path,
      holder::core::render_card_front_matter(card, parsed.links, parsed.milestones, {}) +
          parsed.body
  );
  f.git.real.stage_path(card.rel_path);
  f.fs.remove(root / holder::core::card_rel_path(id));
  f.git.real.remove_path(holder::core::card_rel_path(id));
  f.git.real.commit("Legacy delete card " + id);
  f.cards.soft_delete(id, at, at);
}
} // namespace

TEST_CASE(
    "Repair returns hidden branches to the place their trashed parents held",
    "[cardstore][repair]"
) {
  Fixture f;
  // Roots: before, parent (trashed, hiding child_a and child_b), after.
  f.add(before_id, {}, 1);
  f.add(parent_id, {}, 2);
  f.add(after_id, {}, 3);
  f.add(child_a_id, parent_id, 1, "alpha");
  f.add(child_b_id, parent_id, 2, "beta");
  f.add(grandchild_id, child_a_id);
  // Nested: ancestor > child (trashed) > child2 (trashed) > new_child, so new_child returns to
  // ancestor, where child sat.
  f.add(ancestor_id, {}, 4);
  f.add(child1_id, ancestor_id, 1);
  f.add(child_id, ancestor_id, 2);
  f.add(child2_id, child_id, 1);
  f.add(new_child_id, child2_id, 1);
  legacy_trash(f, parent_id, 5);
  legacy_trash(f, child2_id, 6);
  legacy_trash(f, child_id, 7);

  const auto planned = f.store.plan_hierarchy_repair(f.project.project_id);
  REQUIRE(planned.moved_card_ids == std::vector<std::string>{child_a_id, child_b_id, new_child_id});
  REQUIRE(planned.cycle_card_ids.empty());
  // Planning writes nothing.
  REQUIRE(f.cards.get(child_a_id)->parent_card_id == parent_id);

  const auto head = f.head();
  const auto repaired = f.store.repair_hierarchy(f.project.project_id, 20);
  REQUIRE(repaired.moved_card_ids == planned.moved_card_ids);
  REQUIRE(
      f.order() ==
      std::vector<std::string>{before_id, child_a_id, child_b_id, after_id, ancestor_id}
  );
  REQUIRE(f.order(ancestor_id) == std::vector<std::string>{child1_id, new_child_id});
  REQUIRE(f.cards.get(grandchild_id)->parent_card_id == child_a_id);
  REQUIRE(f.cards.get(grandchild_id)->updated_at == 1);
  holder::git::GitRepo history;
  history.open_existing(f.project.root_path);
  REQUIRE(history.commit_parent_oids(f.head()) == std::vector<std::string>{head});
  for (const auto& id : {child_a_id, child_b_id, new_child_id}) {
    const auto file = holder::core::parse_card_file(f.bytes(id));
    REQUIRE(file.card.parent_card_id == f.cards.get(id)->parent_card_id);
    REQUIRE(file.body == "body " + std::string(id) + "\n#keep\n");
  }

  // Idempotent: nothing left to do, nothing written.
  const auto again = f.store.repair_hierarchy(f.project.project_id, 21);
  REQUIRE(again.moved_card_ids.empty());
  REQUIRE(again.placements.empty());
  REQUIRE(history.commit_parent_oids(f.head()) == std::vector<std::string>{head});

  f.rebuild();
  REQUIRE(
      f.order() ==
      std::vector<std::string>{before_id, child_a_id, child_b_id, after_id, ancestor_id}
  );
  REQUIRE(f.order(ancestor_id) == std::vector<std::string>{child1_id, new_child_id});
}

TEST_CASE(
    "Repair sends cards with a missing parent to the end of the roots",
    "[cardstore][repair]"
) {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(child_id, {}, 2);
  f.db.exec(
      "PRAGMA foreign_keys = OFF; UPDATE cards SET parent_card_id = '" + missing_id +
      "' WHERE card_id = '" + child_id + "'; PRAGMA foreign_keys = ON;"
  );
  const auto repaired = f.store.repair_hierarchy(f.project.project_id, 9);
  REQUIRE(repaired.moved_card_ids == std::vector<std::string>{child_id});
  REQUIRE(f.order() == std::vector<std::string>{before_id, child_id});
  REQUIRE_FALSE(f.cards.get(child_id)->parent_card_id);
}

TEST_CASE("Repair skips a damaged card and moves the others", "[cardstore][repair]") {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(parent_id, {}, 2);
  f.add(after_id, {}, 3);
  f.add(child_a_id, parent_id, 1);
  f.add(child_b_id, parent_id, 2);
  f.add(grandchild_id, child_a_id);
  legacy_trash(f, parent_id, 5);
  const auto damage = [&](const std::string& id) {
    f.git.real.write_file(holder::core::card_rel_path(id), "---\ntitle: [broken\n---\nKeep me\n");
    f.git.real.stage_path(holder::core::card_rel_path(id));
    f.git.real.commit("Damage " + id);
  };
  damage(child_a_id);
  const auto damaged = f.bytes(child_a_id);

  SECTION("among the hidden cards") {
    const auto good = f.bytes(grandchild_id);
    const auto repaired = f.store.repair_hierarchy(f.project.project_id, 20);
    REQUIRE(repaired.moved_card_ids == std::vector<std::string>{child_b_id});
    REQUIRE(f.order() == std::vector<std::string>{before_id, child_b_id, after_id});
    // It keeps its place, its file and the cards under it.
    REQUIRE(f.cards.get(child_a_id)->parent_card_id == parent_id);
    REQUIRE(f.cards.get(grandchild_id)->parent_card_id == child_a_id);
    REQUIRE(f.bytes(grandchild_id) == good);

    // Only the damaged one is left: say so, and write nothing.
    const auto head = f.head();
    REQUIRE_THROWS_AS(
        f.store.repair_hierarchy(f.project.project_id, 21),
        holder::model::CardFileError
    );
    REQUIRE(f.head() == head);
  }
  REQUIRE(f.bytes(child_a_id) == damaged);
}

TEST_CASE("Repair never reorders the siblings of a damaged card", "[cardstore][repair]") {
  Fixture f;
  // Ties leave no room where the hidden card belongs, so its siblings would be re-spaced.
  std::vector<std::string> ids{before_id, parent_id, after_id};
  std::ranges::sort(ids);
  const auto& hiding = ids[1];
  for (const auto& id : ids)
    f.add(id, {}, 100);
  f.add(child_a_id, hiding, 1);
  legacy_trash(f, hiding, 5);
  const auto damaged = GENERATE(0, 2);
  const auto path = holder::core::card_rel_path(ids[damaged]);
  f.git.real.write_file(path, "---\ntitle: [broken\n---\nKeep me\n");
  f.git.real.stage_path(path);
  f.git.real.commit("Damage");

  const auto repaired = f.store.repair_hierarchy(f.project.project_id, 20);
  REQUIRE(repaired.moved_card_ids == std::vector<std::string>{child_a_id});
  REQUIRE(repaired.placements.size() == 1);
  REQUIRE(f.order() == std::vector<std::string>{ids[0], ids[2], child_a_id});
  REQUIRE(f.bytes(ids[damaged]) == "---\ntitle: [broken\n---\nKeep me\n");
}

TEST_CASE("Repair reports parent cycles and leaves them alone", "[cardstore][repair]") {
  Fixture f;
  f.add(child1_id);
  f.add(child2_id, child1_id);
  f.cards.move(child1_id, child2_id, 1, 1);
  const auto head = f.head();
  const auto plan = f.store.repair_hierarchy(f.project.project_id, 9);
  REQUIRE(plan.moved_card_ids.empty());
  REQUIRE(plan.cycle_card_ids == std::vector<std::string>{child1_id, child2_id});
  REQUIRE(f.head() == head);
}

TEST_CASE(
    "Subtree trash takes every live descendant, even beneath trashed ones",
    "[cardstore][lifecycle][subtree]"
) {
  Fixture f;
  f.add(before_id, {}, 1);
  f.add(parent_id, {}, 2);
  f.add(after_id, {}, 3);
  f.add(child_a_id, parent_id, 1);
  f.add(child_b_id, parent_id, 2);
  f.add(grandchild_id, child_a_id);
  f.add(old_trash_id, parent_id, 3);
  f.add(new_child_id, old_trash_id);
  // A card trashed earlier, with a live child left beneath it.
  legacy_trash(f, old_trash_id, 5);
  const auto old_trash = f.bytes(old_trash_id, true);
  const auto head = f.head();

  f.store.trash(parent_id, 10, holder::card::TrashChildren::TrashSubtree);

  REQUIRE(f.order() == std::vector<std::string>{before_id, after_id});
  for (const auto& id : {parent_id, child_a_id, child_b_id, grandchild_id, new_child_id}) {
    REQUIRE(f.cards.get(id)->deleted_at == 10);
    REQUIRE(f.fs.exists(
        std::filesystem::path(f.project.root_path) / holder::core::card_trash_rel_path(id)
    ));
  }
  // Parents are kept inside Trash; the earlier trash keeps its own time and file.
  REQUIRE(f.cards.get(grandchild_id)->parent_card_id == child_a_id);
  REQUIRE(f.cards.get(new_child_id)->parent_card_id == old_trash_id);
  REQUIRE(f.cards.get(old_trash_id)->deleted_at == 5);
  REQUIRE(f.bytes(old_trash_id, true) == old_trash);
  REQUIRE(f.cards.get(before_id)->updated_at == 1);
  holder::git::GitRepo history;
  history.open_existing(f.project.root_path);
  REQUIRE(history.commit_parent_oids(f.head()) == std::vector<std::string>{head});
  REQUIRE(holder::card::TagRepo(f.db).list_tags_for_card(f.project.project_id, child_a_id).empty());

  f.rebuild();
  REQUIRE(f.order() == std::vector<std::string>{before_id, after_id});
  // Restoring the parent first lets a child restored after it reattach.
  f.store.restore(parent_id, 11);
  f.store.restore(child_a_id, 12);
  REQUIRE(f.cards.get(child_a_id)->parent_card_id == parent_id);
  REQUIRE(f.cards.get(grandchild_id)->deleted_at == 10);
}

TEST_CASE("A failed subtree trash changes nothing", "[cardstore][lifecycle][subtree]") {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id);
  f.add(grandchild_id, child_id);
  const auto head = f.head();
  const auto child = f.bytes(child_id);
  SECTION("a descendant write fails") { f.git.writes_until_failure = 3; }
  SECTION("commit fails") { f.git.fail_commit = true; }
  REQUIRE_THROWS(f.store.trash(parent_id, 10, holder::card::TrashChildren::TrashSubtree));
  for (const auto& id : {parent_id, child_id, grandchild_id})
    REQUIRE_FALSE(f.cards.get(id)->deleted_at);
  REQUIRE(f.bytes(child_id) == child);
  REQUIRE(f.head() == head);
  REQUIRE_FALSE(holder::card::CardMutation::pending(f.project.root_path));
}

TEST_CASE(
    "Trash, restore and permanent delete never go through a symlink",
    "[cardstore][symlinks]"
) {
  Fixture f;
  f.add("card-1");
  f.add("card-2");
  f.add("card-3");
  f.store.trash("card-2", 5);
  f.store.trash("card-3", 5);
  const std::filesystem::path root = f.project.root_path;
  const auto outside = f.dir / "outside";
  std::filesystem::create_directories(outside);
  // Moves [relative]'s folder out of the project and leaves a symlink to it in its place.
  const auto link_parent = [&](const std::string& relative) {
    const auto folder = (root / relative).parent_path();
    const auto moved = outside / std::to_string(std::distance(
                                     std::filesystem::directory_iterator(outside),
                                     std::filesystem::directory_iterator{}
                                 ));
    std::filesystem::rename(folder, moved);
    std::error_code linked;
    std::filesystem::create_symlink(moved, folder, linked);
    return std::pair{!linked, moved / std::filesystem::path(relative).filename()};
  };
  const auto journal = root / ".git" / "holder-card-mutation";

  const auto [live_linked, live_outside] = link_parent(holder::core::card_rel_path("card-1"));
  if (!live_linked) return; // Windows without symlink rights.
  CHECK_THROWS_WITH(f.store.trash("card-1", 10), Catch::Matchers::ContainsSubstring("symlink"));
  CHECK(std::filesystem::exists(live_outside));
  CHECK_FALSE(std::filesystem::exists(journal));

  const auto [trash_linked, trash_outside] = link_parent(holder::core::card_trash_rel_path("card-2")
  );
  REQUIRE(trash_linked);
  CHECK_THROWS_WITH(f.store.restore("card-2", 11), Catch::Matchers::ContainsSubstring("symlink"));
  CHECK(std::filesystem::exists(trash_outside));
  CHECK_FALSE(std::filesystem::exists(journal));

  CHECK_THROWS_WITH(f.store.hard_delete("card-3"), Catch::Matchers::ContainsSubstring("symlink"));
  CHECK(std::filesystem::exists(
      trash_outside.parent_path() /
      std::filesystem::path(holder::core::card_trash_rel_path("card-3")).filename()
  ));
}

TEST_CASE("Saving merges changes made since the base revision", "[cardstore][revision]") {
  Fixture f;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (f.dir / "keystore").string());
  const bool encrypted = GENERATE(false, true);
  CAPTURE(encrypted);
  if (encrypted) {
    f.db.exec(
        "UPDATE projects SET privacy_mode = 'encrypted_git' WHERE project_id = 'project-lifecycle'"
    );
    holder::project::ProjectRepo projects(f.db);
    holder::privacy::ensure_encrypted_project_ready(
        f.git.real,
        projects,
        f.project.project_id,
        f.project.root_path,
        {},
        2,
        [] {
          return "revision-key";
        }
    );
    f.project = *projects.get(f.project.project_id);
  }
  f.add(parent_id);
  const auto save = [&](const std::string& content, std::optional<std::string> base) {
    return f.store.save_text(f.project.project_id, parent_id, {std::nullopt, content, base, 5});
  };
  const auto text = [&] {
    return *f.store.get_text(*f.cards.get(parent_id));
  };
  REQUIRE(save("one\n\ntwo\n\nthree\n", std::nullopt));
  const auto base = text().revision;
  CHECK(base == holder::git::GitRepo::blob_id(f.bytes(parent_id)));
  REQUIRE(save("one\n\ntwo\n\nthree, theirs\n", base));
  const auto theirs = text().revision;
  const auto head = f.head();
  const auto original = f.bytes(parent_id);

  SECTION("different parts are both kept, in one commit") {
    REQUIRE(save("one, mine\n\ntwo\n\nthree\n", base));
    CHECK(text().content == "one, mine\n\ntwo\n\nthree, theirs\n");
    CHECK(text().revision != theirs);
    CHECK(f.head() != head);
    f.rebuild();
    CHECK(text().content == "one, mine\n\ntwo\n\nthree, theirs\n");
  }
  SECTION("a clash saves nothing") {
    CHECK_THROWS_AS(save("one\n\ntwo\n\nthree, mine\n", base), holder::model::ConflictError);
    CHECK_THROWS_AS(save("anything", std::string(40, '0')), holder::model::ConflictError);
    CHECK(f.head() == head);
    CHECK(f.bytes(parent_id) == original);
  }
  SECTION("a failed save leaves the card, its index and its history as they were") {
    SECTION("staging") { f.git.fail_stage = true; }
    SECTION("committing") { f.git.fail_commit = true; }
    SECTION("after the commit") { f.git.fail_after_commit = true; }
    CHECK_THROWS(save("one, mine\n\ntwo\n\nthree\n", base));
    f.git.fail_stage = f.git.fail_commit = f.git.fail_after_commit = false;
    CHECK(f.head() == head);
    CHECK(f.bytes(parent_id) == original);
    CHECK(f.cards.get(parent_id)->updated_at == 5);
    REQUIRE(save("one, mine\n\ntwo\n\nthree\n", base));
    CHECK(text().content == "one, mine\n\ntwo\n\nthree, theirs\n");
  }
  SECTION("a card in another project, or none, isn't saved") {
    CHECK_FALSE(f.store.save_text("elsewhere", parent_id, {std::nullopt, "x", base, 5}));
    CHECK_FALSE(f.store.save_text(f.project.project_id, "no-card", {std::nullopt, "x", base, 5}));
  }
}

TEST_CASE(
    "Keeping both versions copies the replaced one beside the card",
    "[cardstore][keep-both]"
) {
  Fixture f;
  f.add(parent_id);
  f.add(before_id, parent_id, 9007199255137754.0);
  f.add(child_id, parent_id, 9007199255137756.0, "Card");
  f.add(missing_id);
  const auto link = [&](const std::string& to) {
    return holder::model::CardLink{
        f.project.project_id,
        child_id,
        to,
        "card",
        "about",
        std::nullopt,
        1,
        std::nullopt
    };
  };
  holder::card::LinkRepo(f.db).upsert_links(
      f.project.project_id,
      child_id,
      {link(before_id), link(child_id), link(missing_id)}
  );
  f.store.update_links(child_id, 2);
  f.store.trash(missing_id, 3);
  f.store.hard_delete(missing_id);

  const auto revision = holder::git::GitRepo::blob_id(f.bytes(child_id));
  const auto kept =
      f.store.keep_both(f.project.project_id, child_id, revision, std::nullopt, "mine\n", 5);
  REQUIRE(kept.found);
  REQUIRE(kept.copy_id);

  const auto check = [&] {
    // No key fits after the last sibling, so the card itself is re-spaced with the others.
    CHECK(f.cards.get(child_id)->sort_key != 9007199255137756.0);
    CHECK(f.order(parent_id) == std::vector<std::string>{before_id, child_id, *kept.copy_id});
    CHECK(f.store.get_text(*f.cards.get(child_id))->content == "mine\n");
    CHECK(
        f.store.get_text(*f.cards.get(*kept.copy_id))->content == "body " + child_id + "\n#keep\n"
    );
    std::map<std::string, std::string> links;
    for (const auto& saved :
         holder::card::LinkRepo(f.db).list_outgoing(f.project.project_id, *kept.copy_id))
      links[saved.to_card_id] = saved.kind;
    CHECK(
        links ==
        std::map<std::string, std::string>{
            {before_id, "about"},
            {*kept.copy_id, "about"},
            {child_id, holder::model::kConflictCopyLinkKind}
        }
    );
  };
  check();
  f.rebuild();
  check();
}

TEST_CASE("Keeping both versions saves neither when it fails", "[cardstore][keep-both]") {
  Fixture f;
  f.add(child_id, {}, 1, "Card");
  const auto head = f.head();
  const auto bytes = f.bytes(child_id);
  SECTION("the second card's write fails") { f.git.writes_until_failure = 2; }
  SECTION("commit fails") { f.git.fail_commit = true; }
  SECTION("failure after Git committed") { f.git.fail_after_commit = true; }
  REQUIRE_THROWS(f.store.keep_both(
      f.project.project_id,
      child_id,
      holder::git::GitRepo::blob_id(bytes),
      "Mine",
      "mine\n",
      5
  ));
  CHECK(f.bytes(child_id) == bytes);
  CHECK(f.head() == head);
  CHECK(f.cards.get(child_id)->title == "Card");
  CHECK(f.order() == std::vector<std::string>{child_id});
  CHECK_FALSE(holder::card::CardMutation::pending(f.project.root_path));
}

TEST_CASE("Keeping both versions puts the copy where it can be found", "[cardstore][keep-both]") {
  Fixture f;
  f.add(parent_id);
  f.add(child_id, parent_id, 1, "Card");
  // Files edited outside Holder can make a card its own ancestor.
  f.db.exec(
      "UPDATE cards SET parent_card_id = '" + child_id + "' WHERE card_id = '" + parent_id + "';"
  );
  const auto kept = f.store.keep_both(
      f.project.project_id,
      child_id,
      holder::git::GitRepo::blob_id(f.bytes(child_id)),
      "Mine",
      "mine\n",
      5
  );
  REQUIRE(kept.copy_id);
  CHECK_FALSE(f.cards.get(*kept.copy_id)->parent_card_id);
  CHECK(f.cards.get(child_id)->parent_card_id == parent_id);
}
