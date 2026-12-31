// The contract's project operations on a context a host makes from its own services, with its own
// projects directory and project registry.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace contract = holder::contract;

struct Host {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};

  Host() {
    context.projects_root = dir / "projects";
    context.registry_path = dir / "projects.json";
  }

  contract::Project make(
      const std::string& name,
      std::optional<std::string> project_id = std::nullopt,
      std::optional<long long> created_at = std::nullopt
  ) {
    contract::NewProject request;
    request.name = name;
    request.project_id = std::move(project_id);
    request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    request.created_at = created_at;
    return contract::create_project(context, request);
  }

  std::vector<std::string> names(
      std::optional<contract::ListProjectsOrder> order = std::nullopt,
      std::optional<std::string> name = std::nullopt,
      std::int32_t limit = 100,
      std::int32_t offset = 0
  ) {
    std::vector<std::string> out;
    for (const auto& project : contract::
             list_projects(context, name, std::nullopt, std::nullopt, order, limit, offset, false))
      out.push_back(project.name);
    return out;
  }
};

// The registry keeps canonical paths, which may spell a directory differently, as macOS's
// /private/var.
bool registered(const Host& host, const contract::Project& project) {
  std::error_code error;
  for (const auto& root : holder::core::ProjectRegistry(host.context.registry_path).roots())
    if (std::filesystem::equivalent(root, project.root_path, error)) return true;
  return false;
}

} // namespace

TEST_CASE(
    "A locked Git configuration leaves project metadata unchanged and allows retry",
    "[contract][projects][project-failures]"
) {
  Host host;
  const auto made = host.make("Work", std::nullopt, 1700000000);
  const auto root = std::filesystem::path(made.root_path);
  holder::git::GitRepo git;
  git.open_existing(root);
  const auto head = git.head_oid();
  REQUIRE(head.has_value());
  const auto manifest = root / ".holder" / "project.json";
  const auto read = [](const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    REQUIRE(input.is_open());
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  };
  const auto original_manifest = read(manifest);
  const auto original_config = read(root / ".git" / "config");
  {
    std::ofstream lock(root / ".git" / "config.lock");
    REQUIRE(lock.is_open());
    lock << "another Git writer\n";
  }
  contract::ProjectUpdate update;
  update.name = "Renamed";
  update.git_remote_url = std::optional<std::string>("https://example.invalid/work.git");
  update.git_provider = std::optional<std::string>("github");
  REQUIRE_THROWS_AS(
      contract::update_project(host.context, made.project_id, update),
      contract::RepositoryLocked
  );
  const auto unchanged = contract::get_project(host.context, made.project_id);
  CHECK(unchanged.name == made.name);
  CHECK(unchanged.git_remote_url == made.git_remote_url);
  CHECK(unchanged.git_provider == made.git_provider);
  CHECK(unchanged.updated_at == made.updated_at);
  CHECK(git.head_oid() == head);
  CHECK(read(manifest) == original_manifest);
  CHECK(read(root / ".git" / "config") == original_config);
  CHECK(registered(host, made));
  REQUIRE(std::filesystem::remove(root / ".git" / "config.lock"));
  const auto updated = contract::update_project(host.context, made.project_id, update);
  CHECK(updated.name == "Renamed");
  CHECK(updated.git_remote_url == "https://example.invalid/work.git");
  CHECK(updated.git_provider == "github");
  CHECK(updated.updated_at > made.updated_at);
  CHECK(git.head_oid() != head);
  CHECK(
      read(root / ".git" / "config").find("https://example.invalid/work.git") != std::string::npos
  );
  CHECK(registered(host, updated));
}

TEST_CASE(
    "A new remote starts with no sync history, and a rename keeps it",
    "[contract][projects][sync]"
) {
  Host host;
  const auto made = host.make("Work", std::nullopt, 1700000000);
  holder::project::ProjectSyncRepo sync(host.db);
  sync.record_pull_result(made.project_id, "succeeded", true, std::nullopt, 100);
  sync.record_push_result(made.project_id, "auth_failed", false, std::string("denied"), 200);

  contract::ProjectUpdate rename;
  rename.name = "Renamed";
  contract::update_project(host.context, made.project_id, rename);
  const auto kept = sync.get(made.project_id);
  REQUIRE(kept.has_value());
  CHECK(kept->last_pull_at == 100);
  CHECK(kept->last_sync_error == "denied");
  CHECK(kept->retry_count == 1);

  contract::ProjectUpdate move;
  move.git_remote_url = std::optional<std::string>("https://example.invalid/other.git");
  contract::update_project(host.context, made.project_id, move);
  const auto fresh = sync.get(made.project_id);
  REQUIRE(fresh.has_value());
  CHECK_FALSE(fresh->last_pull_at.has_value());
  CHECK_FALSE(fresh->last_push_at.has_value());
  CHECK_FALSE(fresh->last_pull_status.has_value());
  CHECK_FALSE(fresh->last_push_status.has_value());
  CHECK_FALSE(fresh->last_sync_error.has_value());
  CHECK(fresh->retry_count == 0);
  CHECK_FALSE(fresh->next_retry_at.has_value());
}

TEST_CASE(
    "A failed project deletion commit restores the registry and database",
    "[contract][projects][project-failures]"
) {
  Host host;
  const auto made = host.make("Keep me");
  contract::NewCard request;
  request.title = "Saved card";
  request.content = "Saved body";
  const auto card = contract::create_card(host.context, made.project_id, request);
  holder::git::GitRepo git;
  git.open_existing(made.root_path);
  const auto head = git.head_oid();
  struct CommitGuard {
    sqlite3* db;
    ~CommitGuard() { sqlite3_commit_hook(db, nullptr, nullptr); }
  } guard{host.db.handle()};
  int rejected = 0;
  sqlite3_commit_hook(
      host.db.handle(),
      +[](void* data) {
        ++*static_cast<int*>(data);
        return 1;
      },
      &rejected
  );
  REQUIRE_THROWS(contract::delete_project(host.context, made.project_id));
  sqlite3_commit_hook(host.db.handle(), nullptr, nullptr);
  REQUIRE(rejected == 1);
  CHECK(contract::get_project(host.context, made.project_id).name == made.name);
  CHECK(registered(host, made));
  const auto saved = contract::get_card(host.context, made.project_id, card.card_id);
  CHECK(saved.title == "Saved card");
  CHECK(saved.content == "Saved body");
  CHECK(git.head_oid() == head);
  CHECK(std::filesystem::exists(made.root_path));
  const auto removed = contract::delete_project(host.context, made.project_id);
  CHECK(removed.project_id == made.project_id);
  REQUIRE_THROWS_AS(contract::get_project(host.context, made.project_id), contract::NotFound);
  CHECK_FALSE(registered(host, made));
  CHECK(std::filesystem::exists(made.root_path));
}

TEST_CASE(
    "Projects are made under the host's directory and known to its registry",
    "[contract][projects]"
) {
  Host host;
  const auto made = host.make("Research notes", "proj-research", 1700000000);
  REQUIRE(made.project_id == "proj-research");
  REQUIRE(made.name == "Research notes");
  REQUIRE(made.privacy_mode == contract::ProjectPrivacyMode::Plain);
  REQUIRE(made.created_at == 1700000000);
  REQUIRE(made.updated_at == 1700000000);
  REQUIRE(made.git_remote_url == std::nullopt);
  REQUIRE(std::filesystem::path(made.root_path).parent_path() == host.dir / "projects");
  REQUIRE(std::filesystem::is_regular_file(
      std::filesystem::path(made.root_path) / ".holder" / "project.json"
  ));
  REQUIRE(registered(host, made));
  REQUIRE(contract::get_project(host.context, "proj-research").name == "Research notes");
  REQUIRE_THROWS_AS(host.make("Again", "proj-research"), contract::Conflict);
  contract::NewProject relative;
  relative.name = "Relative";
  relative.root_path = "notes/relative";
  REQUIRE_THROWS_AS(contract::create_project(host.context, relative), contract::InvalidArgument);
  REQUIRE_FALSE(std::filesystem::exists("notes/relative"));
  REQUIRE_THROWS_AS(contract::get_project(host.context, "no-such-project"), contract::NotFound);
}

TEST_CASE(
    "Project settings change one at a time, and a change of nothing writes nothing",
    "[contract][projects]"
) {
  Host host;
  const auto made = host.make("Work", std::nullopt, 1700000000);
  contract::ProjectUpdate nothing;
  REQUIRE(
      contract::update_project(host.context, made.project_id, nothing).updated_at == made.updated_at
  );

  contract::ProjectUpdate remote;
  remote.git_remote_url = std::optional<std::string>("https://example.com/work.git");
  auto updated = contract::update_project(host.context, made.project_id, remote);
  REQUIRE(updated.git_remote_url == "https://example.com/work.git");
  REQUIRE(updated.name == "Work");
  REQUIRE(updated.updated_at > made.updated_at);
  // The remote is in the repository's own configuration.
  {
    // Closed again before the next update, which Windows would otherwise stop rewriting the file.
    std::ifstream config(std::filesystem::path(updated.root_path) / ".git" / "config");
    const std::string text(
        (std::istreambuf_iterator<char>(config)),
        std::istreambuf_iterator<char>()
    );
    REQUIRE(text.find("https://example.com/work.git") != std::string::npos);
  }

  contract::ProjectUpdate rename;
  rename.name = "Day job";
  rename.git_remote_url = std::optional<std::string>{};
  updated = contract::update_project(host.context, made.project_id, rename);
  REQUIRE(updated.name == "Day job");
  REQUIRE(updated.git_remote_url == std::nullopt);
  REQUIRE_THROWS_AS(
      contract::update_project(host.context, "no-such-project", rename),
      contract::NotFound
  );
}

TEST_CASE(
    "Projects list with filters, orders and pages, Home first by default",
    "[contract][projects]"
) {
  Host host;
  host.make("Alpha", std::nullopt, 100);
  host.make("Home", std::nullopt, 50);
  host.make("Beta", std::nullopt, 200);
  using Order = contract::ListProjectsOrder;
  REQUIRE(host.names() == std::vector<std::string>{"Home", "Beta", "Alpha"});
  REQUIRE(host.names(Order::UpdatedAtDesc) == std::vector<std::string>{"Beta", "Alpha", "Home"});
  REQUIRE(host.names(Order::NameAsc) == std::vector<std::string>{"Alpha", "Beta", "Home"});
  REQUIRE(host.names(Order::CreatedAtAsc, std::nullopt, 1, 1) == std::vector<std::string>{"Alpha"});
  REQUIRE(host.names(std::nullopt, "ta") == std::vector<std::string>{"Beta"});
  const auto after =
      contract::list_projects(host.context, std::nullopt, 100, 150, std::nullopt, 100, 0, true);
  REQUIRE(after.size() == 1);
  REQUIRE(after[0].name == "Alpha");
  REQUIRE(after[0].card_count == 0);
  REQUIRE(after[0].root_card_count == 0);
}

TEST_CASE("Removing a project keeps its files and remembers the removal", "[contract][projects]") {
  Host host;
  const auto made = host.make("Old", "proj-old");
  const auto removed = contract::delete_project(host.context, "proj-old");
  REQUIRE(removed.project_id == "proj-old");
  REQUIRE_THROWS_AS(contract::get_project(host.context, "proj-old"), contract::NotFound);
  REQUIRE(std::filesystem::is_directory(made.root_path));
  REQUIRE_FALSE(registered(host, made));
  REQUIRE_THROWS_AS(contract::delete_project(host.context, "proj-old"), contract::NotFound);
}

TEST_CASE(
    "ensure_home_project makes Home once, first in the project list and in the registry",
    "[contract][projects]"
) {
  Host host;
  const auto home = contract::ensure_home_project(host.context);
  REQUIRE(home.project);
  REQUIRE(home.project->name == contract::HOME_PROJECT_NAME);
  REQUIRE(home.project->privacy_mode == contract::ProjectPrivacyMode::EncryptedGit);
  const auto cards = contract::list_cards(
      host.context,
      home.project->project_id,
      std::nullopt,
      std::nullopt,
      contract::ListCardsOrder::SortKeyAsc,
      10,
      std::nullopt,
      true,
      false,
      std::nullopt
  );
  REQUIRE(cards.items.size() == 1);
  REQUIRE(cards.items[0].title == "Welcome to Holder");
  REQUIRE(cards.items[0].content == std::string(contract::WELCOME_CARD));

  REQUIRE_FALSE(contract::ensure_home_project(host.context).project);
  host.make("Another");
  REQUIRE(host.names() == std::vector<std::string>{"Home", "Another"});
  std::ifstream registry(host.context.registry_path);
  const std::string text{
      std::istreambuf_iterator<char>(registry),
      std::istreambuf_iterator<char>()
  };
  REQUIRE(text.find(home.project->project_id) != std::string::npos);
}

TEST_CASE("Home can be recovered but not shared", "[contract][projects][home]") {
  Host host;
  const auto home = contract::ensure_home_project(host.context).project.value();
  const auto other = host.make("Home");
  CHECK(home.is_home);
  CHECK_FALSE(home.can_be_shared);
  CHECK_FALSE(other.is_home);
  CHECK(other.can_be_shared);

  // Its mark says it is Home, not its name, which could be changed once.
  holder::project::ProjectRepo(host.db).update_name(home.project_id, "My things", 5);
  CHECK(contract::get_project(host.context, home.project_id).is_home);
  CHECK(host.names() == std::vector<std::string>{"My things", "Home"});

  using Purpose = contract::RecoveryTokenExportRequestPurpose;
  try {
    contract::export_project_recovery_token(
        host.context,
        home.project_id,
        {"velvet badger lantern"}
    );
    FAIL("Home was shared");
  } catch (const contract::Conflict& error) {
    CHECK(std::string(error.what()) == contract::HOME_IS_PRIVATE);
  }
  const auto file = contract::export_project_recovery_token(
      host.context,
      home.project_id,
      {"velvet badger lantern", Purpose::Recover}
  );
  CHECK_FALSE(file.recovery_token.empty());

  // On another device it opens as before.
  Host another;
  const auto opened = contract::import_recovery_token_global(
      another.context,
      {"velvet badger lantern", file.recovery_token}
  );
  CHECK(opened.project_id == home.project_id);
}

TEST_CASE("ensure_home_project leaves a device with any project alone", "[contract][projects]") {
  Host host;
  host.make("Plain one");
  REQUIRE_FALSE(contract::ensure_home_project(host.context).project);
  REQUIRE(host.names() == std::vector<std::string>{"Plain one"});
}

TEST_CASE(
    "Project activity says how many cards each project has and when one last changed",
    "[contract][projects]"
) {
  Host host;
  const auto busy = host.make("Busy");
  const auto empty = host.make("Empty");
  const auto card_at = [&](const std::string& title, long long at) {
    contract::NewCard request;
    request.title = title;
    request.created_at = at;
    request.updated_at = at;
    return contract::create_card(host.context, busy.project_id, request);
  };
  const auto activity = [&](const std::string& project_id) {
    for (const auto& project : contract::list_project_activity(host.context))
      if (project.project_id == project_id) return project;
    FAIL("no activity for " << project_id);
    return contract::ProjectCardActivity{};
  };

  REQUIRE(activity(empty.project_id).card_count == 0);
  REQUIRE_FALSE(activity(empty.project_id).last_card_change_at.has_value());
  card_at("Older", 100);
  const auto newer = card_at("Newer", 300);
  REQUIRE(activity(busy.project_id).card_count == 2);
  REQUIRE(activity(busy.project_id).last_card_change_at == 300);
  // Moving a card to the trash is a change, and leaves one live card.
  const auto trashed = contract::trash_card(
      host.context,
      busy.project_id,
      newer.card_id,
      contract::TrashCardChildren::Promote
  );
  REQUIRE(trashed.deleted_at.has_value());
  REQUIRE(activity(busy.project_id).card_count == 1);
  REQUIRE(
      activity(busy.project_id).last_card_change_at ==
      std::max(*trashed.deleted_at, trashed.updated_at)
  );
}
