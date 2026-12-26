#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/RepoLocks.h"

#include <sqlite3.h>

#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace {

namespace contract = holder::contract;

struct Host {
  explicit Host(const std::filesystem::path& dir)
      : db(holder::test::open_db_with_schema(dir / "holder.db")) {
    context.projects_root = dir / "projects";
  }
  holder::platform::Db db;
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
};

// Runs another thread's edit at the first moment after the save's commit that the project is
// unlocked while the saving thread is still reading its reply. Each statement is such a moment, so
// nothing depends on how the threads are scheduled.
class EditBeforeReply {
 public:
  EditBeforeReply(sqlite3* db, std::string root, std::function<void()> edit)
      : db_(db),
        root_(std::move(root)),
        edit_(std::move(edit)) {
    sqlite3_trace_v2(db_, SQLITE_TRACE_STMT, trace, this);
  }
  ~EditBeforeReply() { sqlite3_trace_v2(db_, 0, nullptr, nullptr); }
  EditBeforeReply(const EditBeforeReply&) = delete;
  EditBeforeReply& operator=(const EditBeforeReply&) = delete;
  int statements_after_commit = 0;
  bool edited = false;

 private:
  static int trace(unsigned, void* raw, void* statement, void*) {
    auto& self = *static_cast<EditBeforeReply*>(raw);
    const std::string sql = sqlite3_sql(static_cast<sqlite3_stmt*>(statement));
    if (!self.committed_) {
      self.committed_ = sql.starts_with("COMMIT");
      return 0;
    }
    ++self.statements_after_commit;
    if (self.edited) return 0;
    std::thread([&] {
      const auto mutex = holder::git::repo_mutex_for(self.root_);
      const std::unique_lock lock(*mutex, std::try_to_lock);
      if (!lock) return;
      self.edited = true;
      self.edit_();
    }).join();
    return 0;
  }
  sqlite3* db_;
  std::string root_;
  std::function<void()> edit_;
  bool committed_ = false;
};

} // namespace

TEST_CASE("A save's reply is what it saved, not a later edit", "[contract][card-saves]") {
  const auto dir = holder::test::make_temp_dir();
  Host host(dir);
  Host other(dir);
  contract::NewProject new_project;
  new_project.name = "Saves";
  new_project.privacy_mode = contract::NewProjectPrivacyMode::Plain;
  const auto project = contract::create_project(host.context, new_project);
  contract::NewCard new_card;
  new_card.title = "Card";
  new_card.content = "first\n";
  const auto card = contract::create_card(host.context, project.project_id, new_card);

  const auto edit = [&] {
    contract::CardUpdate later;
    later.content = "later\n";
    later.overwrite = true;
    contract::update_card(other.context, project.project_id, card.card_id, later);
  };
  EditBeforeReply race(host.db.handle(), project.root_path, edit);
  std::optional<contract::Card> saved;
  SECTION("update_card") {
    contract::CardUpdate update;
    update.content = "mine\n";
    update.base_revision = card.revision;
    saved = contract::update_card(host.context, project.project_id, card.card_id, update);
  }
  SECTION("keep_both_card_versions") {
    contract::CardVersionToKeep version;
    version.replaced_revision = card.revision;
    version.content = "mine\n";
    auto kept =
        contract::keep_both_card_versions(host.context, project.project_id, card.card_id, version);
    saved = std::move(kept.card);
    REQUIRE(kept.copy_card);
    CHECK(kept.copy_card->content == "first\n");
  }
  REQUIRE(saved);
  CHECK(race.statements_after_commit > 0);
  CHECK_FALSE(race.edited);
  CHECK(saved->content == "mine\n");
}
