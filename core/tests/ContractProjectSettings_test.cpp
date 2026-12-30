// What a project's people chose for it, and what Git's own history says without that. Commit
// messages are never encrypted, so everybody who can read the repository can read them.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/AiMessageFile.h"
#include "ai/AiMessagePaths.h"
#include "ai/AiMessageRepo.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "history/FirstPush.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ManifestBody.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSettings.h"
#include "project/Rebuilder.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace contract = holder::contract;

// In every name below, and in nothing Holder writes.
const std::string kSecret = "Rhubarb";

struct Host {
  fs::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string project_id;

  explicit Host(bool encrypted = true) {
    fs::create_directories(dir / "keys");
    context.data_dir = dir / "data";
    context.projects_root = dir / "projects";
    contract::NewProject request;
    request.name = "Garden";
    request.privacy_mode = encrypted ? contract::NewProjectPrivacyMode::EncryptedGit
                                     : contract::NewProjectPrivacyMode::Plain;
    project_id = contract::create_project(context, request).project_id;
  }

  std::string add(const std::string& title, std::optional<std::string> parent = {}) {
    contract::NewCard card;
    card.title = title;
    card.parent_card_id = std::move(parent);
    return contract::create_card(context, project_id, card).card_id;
  }

  void rename(const std::string& card_id, const std::string& title) {
    contract::CardUpdate update;
    update.title = title;
    update.base_revision = contract::get_card(context, project_id, card_id).revision;
    contract::update_card(context, project_id, card_id, update);
  }

  void titles_in_history(bool on) {
    CHECK(
        contract::update_project_settings(context, project_id, {on}).card_titles_in_git_history ==
        on
    );
  }

  holder::model::Project project() { return *holder::project::ProjectRepo(db).get(project_id); }

  // What anybody with the repository can read, newest first.
  std::vector<std::string> git_messages() {
    holder::git::GitRepo repo;
    repo.open_existing(project().root_path);
    std::vector<std::string> out;
    for (const auto& commit : repo.history_all(200, std::nullopt).commits)
      out.push_back(commit.message);
    return out;
  }

  // What Holder shows, newest first.
  std::vector<std::string> shown_messages() {
    std::vector<std::string> out;
    for (const auto& activity :
         contract::list_project_history(context, project_id, 200, std::nullopt, std::nullopt)
             .activities)
      out.push_back(activity.message);
    return out;
  }
};

bool contains(const std::vector<std::string>& messages, const std::string& message) {
  return std::ranges::find(messages, message) != messages.end();
}

bool any_says(const std::vector<std::string>& messages, const std::string& text) {
  return std::ranges::any_of(messages, [&](const auto& message) {
    return message.find(text) != std::string::npos;
  });
}

// Everything that names a card, file or storage location in a commit message. Returns their IDs.
std::vector<std::string> do_everything(Host& host) {
  auto& context = host.context;
  const auto& project = host.project_id;
  const auto crumble = host.add("Rhubarb crumble");
  const auto pie = host.add("Rhubarb pie");
  const auto child = host.add("Rhubarb custard", pie);
  host.rename(crumble, "Rhubarb fool");

  contract::CardMove into{contract::CardMoveIntent::Into, crumble, {}};
  contract::move_card(context, project, pie, into);
  contract::add_card_tag(context, project, crumble, "pudding");
  contract::remove_card_tag(context, project, crumble, "pudding");
  contract::NewLink link;
  link.target_type = contract::NewLinkTargetType::Card;
  link.target_id = child;
  contract::add_card_link(context, project, crumble, link);
  contract::remove_card_link(
      context,
      project,
      crumble,
      contract::RemoveCardLinkTargetType::Card,
      child,
      "ref",
      std::nullopt
  );
  contract::NewMilestone milestone;
  milestone.description = "Rhubarb season";
  const auto season = contract::add_card_milestone(context, project, crumble, milestone);
  contract::MilestoneUpdate later;
  later.dates = {{"due", "2027-04-01", std::nullopt}};
  contract::update_card_milestone(context, project, crumble, season.milestone_id, later);
  contract::remove_card_milestone(context, project, crumble, season.milestone_id);

  CHECK(contract::get_card(context, project, crumble).title == "Rhubarb fool");
  host.rename(crumble, "Rhubarb jam");
  contract::CardVersionToKeep kept;
  kept.replaced_revision = contract::get_card(context, project, crumble).revision;
  kept.title = "Rhubarb gin";
  kept.content = "Both";
  const auto copy = contract::keep_both_card_versions(context, project, crumble, kept).copy_card;
  holder::card::CardStore store(context.db, &context.fts, nullptr, &host.git);
  store.save_conflict_resolution(project, crumble, "Rhubarb cordial", "Settled", 10);
  if (copy) store.separate_conflict_copy(project, copy->card_id, "Rhubarb wine", 11);

  contract::NewStorageLocation place;
  place.project_id = project;
  place.name = "Rhubarb drive";
  place.provider = contract::NewStorageLocationProvider::LocalDirectory;
  const auto location = contract::create_storage_location(context, place).location_id;
  contract::StorageLocationUpdate renamed_place;
  renamed_place.name = "Rhubarb backup drive";
  contract::update_storage_location(context, location, renamed_place);
  const auto source = host.dir / "Rhubarb recipe.txt";
  std::ofstream(source) << "Stew it.";
  const auto file =
      contract::import_asset_file(context, {project, crumble, location, source.string()});
  contract::ResourceUpdate relabel;
  relabel.label = "Rhubarb recipe, 1950";
  contract::update_resource(context, project, file.resource_id, relabel);
  contract::delete_resource(context, project, file.resource_id);
  const auto spare = contract::create_storage_location(context, place).location_id;
  contract::delete_storage_location(context, spare);

  contract::trash_card(context, project, child, contract::TrashCardChildren::Promote);
  contract::restore_card(context, project, child);
  contract::trash_card(context, project, crumble, contract::TrashCardChildren::TrashSubtree);
  contract::empty_trash(context, project, contract::EmptyTrashType::All);
  return {crumble, pie, child, location, spare, file.resource_id};
}

} // namespace

TEST_CASE(
    "Git's history of an encrypted project names nothing unless its people chose that",
    "[contract][projects][project-settings]"
) {
  Host host;
  CHECK_FALSE(
      contract::get_project_settings(host.context, host.project_id).card_titles_in_git_history
  );
  const auto card = host.add("Rhubarb crumble");
  CHECK(host.git_messages().front() == "Add card " + card);

  host.titles_in_history(true);
  const auto commits = host.git_messages().size();
  host.titles_in_history(true); // Nothing to change, so nothing is written.
  CHECK(host.git_messages().size() == commits);
  host.rename(card, "Rhubarb pie");
  CHECK(host.git_messages().front() == "Update card Rhubarb pie");

  host.titles_in_history(false);
  host.rename(card, "Rhubarb tart");
  CHECK(host.git_messages().front() == "Update card " + card);
  // An update that says nothing about it leaves it alone.
  host.titles_in_history(true);
  CHECK(contract::update_project_settings(host.context, host.project_id, {})
            .card_titles_in_git_history);
  CHECK_THROWS_AS(contract::get_project_settings(host.context, "missing"), contract::NotFound);
  CHECK_THROWS_AS(
      contract::update_project_settings(host.context, "missing", {true}),
      contract::NotFound
  );
}

TEST_CASE(
    "Nothing done to cards, files or storage locations puts a name in Git's history",
    "[contract][projects][project-settings]"
) {
  Host host;
  const auto ids = do_everything(host);

  const auto written = host.git_messages();
  for (const auto& message : written) {
    CAPTURE(message);
    CHECK(message.find(kSecret) == std::string::npos);
  }
  // Each kind of change is there, so the check above looked at all of them.
  for (const auto* start :
       {"Add card ",
        "Update card ",
        "Move card ",
        "Update links for ",
        "Add milestone for ",
        "Update milestone for ",
        "Remove milestone from ",
        "Keep both versions of ",
        "Resolve conflict for ",
        "Update storage location ",
        "Remove storage location ",
        "Attach ",
        "Update resource ",
        "Remove resource ",
        "Delete card ",
        "Restore card ",
        "Permanently delete card "}) {
    CAPTURE(start);
    CHECK(any_says(written, start));
  }

  // Holder itself still says what each was called, also of what is gone.
  const auto shown = host.shown_messages();
  CHECK(shown.size() == written.size());
  for (const auto& id : ids) {
    CAPTURE(id);
    CHECK_FALSE(any_says(shown, id));
  }
  CHECK(contains(shown, "Add card Rhubarb crumble"));
  CHECK(contains(shown, "Update card Rhubarb fool"));
  CHECK(contains(shown, "Remove storage location Rhubarb drive"));
  CHECK(contains(shown, "Attach Rhubarb recipe.txt"));
  CHECK(contains(shown, "Remove resource Rhubarb recipe, 1950"));
  CHECK(any_says(shown, "Permanently delete card Rhubarb"));
}

TEST_CASE(
    "A card's history shows titles where Git has only its ID",
    "[contract][projects][project-settings][history]"
) {
  Host host;
  const auto card = host.add("Rhubarb crumble");
  host.rename(card, "Rhubarb pie");
  std::vector<std::string> messages;
  std::vector<std::string> kinds;
  for (const auto& entry :
       contract::list_card_history(host.context, host.project_id, card, 50, std::nullopt).entries) {
    kinds.push_back(entry.kind);
    for (const auto& save : entry.saves)
      messages.push_back(save.message);
  }
  CHECK(kinds == std::vector<std::string>{"updated", "created"});
  CHECK(
      messages == std::vector<std::string>{"Update card Rhubarb pie", "Add card Rhubarb crumble"}
  );
}

TEST_CASE(
    "A conflicted copy is called one in Git's history, but not by its title",
    "[contract][projects][project-settings][history]"
) {
  Host host;
  const auto copy = host.add("Rhubarb pie (conflicted copy)");
  CHECK(host.git_messages().front() == "Add card " + copy + " (conflicted copy)");
  CHECK(host.shown_messages().front() == "Add card Rhubarb pie (conflicted copy)");
  host.titles_in_history(true);
  host.add("Fool (conflicted copy)");
  CHECK(host.git_messages().front() == "Add card Fool (conflicted copy)");
}

TEST_CASE(
    "A project that isn't encrypted has its titles in Git's history, as in its files",
    "[contract][projects][project-settings]"
) {
  Host host(false);
  host.add("Rhubarb crumble");
  CHECK(host.git_messages().front() == "Add card Rhubarb crumble");
  CHECK(host.shown_messages().front() == "Add card Rhubarb crumble");
}

TEST_CASE(
    "Renaming a project keeps its settings, and what a newer Holder added",
    "[contract][projects][project-settings]"
) {
  Host host;
  host.titles_in_history(true);
  auto project = host.project();
  auto body = holder::project::read_manifest_body(project);
  body["from_the_future"] = "kept";
  {
    auto operation = host.git.lock_operation(project.root_path);
    host.git.open_for_writing(project.root_path);
    holder::project::write_manifest_body(host.git, project, body);
    host.git.commit("Update project metadata");
  }
  contract::ProjectUpdate update;
  update.name = "Allotment";
  contract::update_project(host.context, host.project_id, update);
  project = host.project();
  body = holder::project::read_manifest_body(project);
  CHECK(body.at("name") == "Allotment");
  CHECK(body.at("from_the_future") == "kept");
  CHECK(contract::get_project_settings(host.context, host.project_id).card_titles_in_git_history);
  // The file itself stays encrypted.
  std::ifstream in(fs::path(project.root_path) / holder::project::kProjectManifestPath);
  const std::string raw{std::istreambuf_iterator<char>(in), {}};
  CHECK(raw.find("card_titles") == std::string::npos);
}

TEST_CASE(
    "Names stay out of Git's history when the project's settings can't be read",
    "[projects][project-settings]"
) {
  Host host;
  host.titles_in_history(true);
  const auto project = host.project();
  CHECK(holder::project::name_in_git_history(project, "Rhubarb", "id") == "Rhubarb");
  std::ofstream(fs::path(project.root_path) / holder::project::kProjectManifestPath) << "damaged";
  CHECK(holder::project::name_in_git_history(project, "Rhubarb", "id") == "id");
}

TEST_CASE(
    "A project waiting for its first sync has no settings yet",
    "[contract][projects][project-settings]"
) {
  Host host;
  holder::project::mark_pending_recovery(host.project().root_path, host.project_id);
  CHECK_THROWS_AS(
      contract::get_project_settings(host.context, host.project_id),
      contract::Conflict
  );
  const auto commits = host.git_messages().size();
  CHECK_THROWS_AS(
      contract::update_project_settings(host.context, host.project_id, {true}),
      contract::Conflict
  );
  CHECK(host.git_messages().size() == commits);
}

namespace {

// An empty repository on a server.
std::string new_server(const Host& host, const std::string& name) {
  const auto path = host.dir / name;
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, path.string().c_str(), 1) == 0);
  git_repository_free(repo);
  return path.string();
}

void use_server(Host& host, const std::optional<std::string>& address) {
  contract::ProjectUpdate update;
  update.git_remote_url = address;
  contract::update_project(host.context, host.project_id, update);
}

void sync(Host& host) {
  const auto result = holder::sync::run_project_sync(
      host.db,
      &host.fts,
      host.git,
      host.project_id,
      {.pull = true, .push = true, .branch = "", .now = 100}
  );
  INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
  REQUIRE(result.succeeded());
}

std::vector<holder::git::GitHistoryCommit> commits(const std::string& root) {
  holder::git::GitRepo repo;
  repo.open_existing(root);
  return repo.history_all(200, std::nullopt).commits;
}

// A project from before names stayed out of Git's history: every message has them.
void as_older_holder_left_it(Host& host) {
  host.titles_in_history(true);
  do_everything(host);
  host.titles_in_history(false);
}

} // namespace

TEST_CASE("The first push takes names out of older commits", "[projects][first-push]") {
  Host host;
  as_older_holder_left_it(host);
  const auto root = host.project().root_path;
  REQUIRE(any_says(host.git_messages(), kSecret));
  const auto shown = host.shown_messages();
  const auto before = commits(root);

  use_server(host, new_server(host, "server.git"));
  sync(host);
  for (const auto& message : host.git_messages()) {
    CAPTURE(message);
    CHECK(message.find(kSecret) == std::string::npos);
    CHECK(message.find("(unknown)") == std::string::npos);
  }
  // Setting the server was a commit of its own.
  auto after = commits(root);
  REQUIRE(after.size() == before.size() + 1);
  after.erase(after.begin());
  for (std::size_t i = 0; i < before.size(); ++i) {
    CAPTURE(before[i].message, after[i].message);
    CHECK(after[i].author_name == before[i].author_name);
    CHECK(after[i].author_email == before[i].author_email);
    CHECK(after[i].authored_at == before[i].authored_at);
    CHECK(after[i].committed_at == before[i].committed_at);
    CHECK(after[i].changed_paths == before[i].changed_paths);
    CHECK(after[i].parent_oids.size() == before[i].parent_oids.size());
  }
  // Holder shows what it did before.
  auto shown_now = host.shown_messages();
  shown_now.erase(shown_now.begin());
  CHECK(shown_now == shown);

  // Only once: the next sync leaves the commits alone.
  const auto head = commits(root).front().oid;
  sync(host);
  CHECK(commits(root).front().oid == head);
  CHECK(holder::history::may_be_shared(root));
}

TEST_CASE("Commits another copy may have are never reworded", "[projects][first-push]") {
  Host host;
  as_older_holder_left_it(host);
  const auto root = fs::path(host.project().root_path);
  // As an older Holder pushed it, names and all.
  host.titles_in_history(true);
  use_server(host, new_server(host, "first.git"));
  sync(host);
  sync(host);
  host.titles_in_history(false);
  const auto old = commits(root.string()).size();
  const auto oldest = commits(root.string())[old - 5].oid;

  // An older Holder left no note.
  fs::remove(root / ".git" / "holder-shared");
  SECTION("while it has its server") {}
  SECTION("after moving to a new, empty one") {
    use_server(host, new_server(host, "second.git"));
    sync(host);
  }
  SECTION("after an older Holder removed its server") {
    host.git.open_or_init(root);
    host.git.remove_remote("origin");
    fs::remove(root / ".git" / "holder-shared");
    use_server(host, new_server(host, "second.git"));
    sync(host);
  }
  CHECK(holder::history::clean_before_first_push(host.project()) == 0);
  const auto now = commits(root.string());
  CHECK(now[now.size() - 5].oid == oldest);
  CHECK(any_says(host.git_messages(), kSecret));
}

TEST_CASE("Names stay where people chose them or the files have them", "[projects][first-push]") {
  Host host(GENERATE(true, false));
  if (host.project().privacy_mode == "encrypted_git") host.titles_in_history(true);
  host.add("Rhubarb crumble");
  CHECK(holder::history::clean_before_first_push(host.project()) == 0);
  CHECK(any_says(host.git_messages(), kSecret));
}

TEST_CASE("Older wordings lose their names too", "[projects][first-push]") {
  Host host;
  const auto project = host.project();
  const auto card = host.add("Rhubarb crumble");
  const auto commit = [&](const std::string& message) {
    auto operation = host.git.lock_operation(project.root_path);
    host.git.open_for_writing(project.root_path);
    host.git.commit(message);
  };
  const auto unchanged = host.git_messages();
  commit("Record device Rhubarb's phone");
  commit("Remove device record Rhubarb's phone");
  commit("Merge project Rhubarb changed on two devices");
  commit("Merge project files changed on two devices");
  commit("Keep Rhubarb edited on another device out of Trash");
  commit("Merge changes to 3 cards made on two devices");
  commit("Update card Rhubarb and 3 more"); // Nothing says which card it was.
  commit("Tidy up by hand");
  CHECK(holder::history::clean_before_first_push(project) == 5);
  auto now = host.git_messages();
  const std::vector<std::string> newest(now.begin(), now.begin() + 8);
  CHECK(
      newest ==
      std::vector<std::string>{
          "Tidy up by hand",
          "Update card (unknown) and 3 more",
          "Merge changes to 3 cards made on two devices",
          "Keep 1 card edited on another device out of Trash",
          "Merge project files changed on two devices",
          "Merge project settings changed on two devices",
          "Remove a device record",
          "Record a device"
      }
  );
  CHECK(std::vector<std::string>(now.begin() + 8, now.end()) == unchanged);
  CHECK(holder::history::clean_before_first_push(project) == 0);
}

TEST_CASE("Names aren't lost when the key can't be read", "[projects][first-push]") {
  Host host;
  const bool stay_on = GENERATE(false, true);
  host.titles_in_history(true);
  const auto parent = host.add("Rhubarb one");
  host.add("Rhubarb two", parent);
  contract::trash_card(
      host.context,
      host.project_id,
      parent,
      contract::TrashCardChildren::TrashSubtree
  );
  if (!stay_on) host.titles_in_history(false);
  use_server(host, new_server(host, "server.git"));
  const auto before = host.git_messages();
  const auto shown = host.shown_messages();

  fs::rename(host.dir / "keys", host.dir / "keys-away");
  fs::create_directories(host.dir / "keys");
  const auto locked = holder::sync::run_project_sync(
      host.db,
      &host.fts,
      host.git,
      host.project_id,
      {.pull = true, .push = true, .branch = "", .now = 100}
  );
  CHECK_FALSE(locked.succeeded());
  CHECK(host.git_messages() == before);

  fs::remove_all(host.dir / "keys");
  fs::rename(host.dir / "keys-away", host.dir / "keys");
  sync(host);
  CHECK((host.git_messages() == before) == stay_on);
  CHECK_FALSE(any_says(host.git_messages(), "(unknown)"));
  CHECK(host.shown_messages() == shown);
}

TEST_CASE("Older commits stay as they are while settings can't be read", "[first-push]") {
  Host host;
  host.titles_in_history(true);
  host.add("Rhubarb one");
  const auto before = host.git_messages();
  const auto file = fs::path(host.project().root_path) / holder::project::kProjectManifestPath;
  fs::copy_file(file, host.dir / "settings");
  if (GENERATE(false, true))
    fs::remove(file);
  else
    std::ofstream(file) << "damaged";
  CHECK_THROWS(holder::history::clean_before_first_push(host.project()));
  CHECK_THROWS(holder::history::clean_before_first_pull(host.project()));
  CHECK(host.git_messages() == before);
  fs::copy_file(host.dir / "settings", file, fs::copy_options::overwrite_existing);
  CHECK(holder::history::clean_before_first_push(host.project()) == 0);
  CHECK(host.git_messages() == before);
}

TEST_CASE("Two copies of a project that never synced can sync", "[projects][first-push]") {
  // Somebody copied the folder to another device, and each changed something.
  Host host;
  as_older_holder_left_it(host);
  // The first may have been synced by an older Holder, with the names.
  const bool with_names = GENERATE(false, true);
  const auto one = host.add("Rhubarb on both");
  const fs::path copy = host.dir / "copy";
  fs::copy(host.project().root_path, copy, fs::copy_options::recursive);
  auto other_db = holder::test::open_db_with_schema(host.dir / "other.db");
  holder::index::FtsIndexer other_fts(other_db);
  holder::git::RealGitOps other_git;
  auto project = host.project();
  project.root_path = copy.string();
  project.git_remote_url = new_server(host, "server.git");
  holder::project::ProjectRepo(other_db).create(project);
  holder::store::Rebuilder(other_db, &other_fts).rebuild_project(project);
  holder::card::CardStore(other_db, &other_fts, nullptr, &other_git)
      .update_content(one, "From the copy", std::nullopt, 50);
  const auto mine = host.add("Rhubarb here");
  const auto card_count = [&] {
    return holder::card::CardRepo(host.db).list_all(host.project_id).size();
  };
  const auto cards = card_count();

  use_server(host, project.git_remote_url);
  if (with_names) std::ofstream(fs::path(host.project().root_path) / ".git" / "holder-shared");
  sync(host);
  CHECK(any_says(host.git_messages(), "Rhubarb pie") == with_names);
  const auto sync_copy = [&] {
    const auto result = holder::sync::run_project_sync(
        other_db,
        &other_fts,
        other_git,
        project.project_id,
        {.pull = true, .push = true, .branch = "", .now = 200}
    );
    INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  };
  sync_copy();
  sync(host);
  CHECK(holder::card::CardRepo(other_db).get(mine));
  CHECK(contract::get_card(host.context, host.project_id, one).content == "From the copy");
  CHECK(card_count() == cards);
}

namespace {

// All that a Git folder holds, reachable from its branch.
std::string everything_in(const std::string& root) {
  std::string out;
  holder::git::GitRepo repo;
  repo.open_existing(root);
  for (const auto& commit : repo.history_all(200, std::nullopt).commits) {
    out += commit.message + "\n";
    for (const auto& path : commit.changed_paths)
      out += repo.read_blob_at(commit.oid, path).value_or("") + "\n";
  }
  return out;
}

} // namespace

TEST_CASE("The first push encrypts AI messages in older commits", "[projects][ai][first-push]") {
  Host host;
  const bool names = GENERATE(false, true);
  if (names) host.titles_in_history(true);
  const auto project = host.project();
  const fs::path root = project.root_path;
  const std::string id = "44444444-4444-4444-8444-444444444444";
  holder::model::AiThread thread;
  thread.thread_id = "33333333-3333-4333-8333-333333333333";
  thread.project_id = project.project_id;
  thread.title = "Chat";
  thread.created_at = thread.updated_at = 1;
  holder::ai::AiThreadRepo(host.db).create(thread);
  {
    auto operation = host.git.lock_operation(root);
    host.git.open_for_writing(root);
    holder::ai::write_ai_thread_manifest(host.git, project, thread);
    host.git.commit("Add durable AI thread metadata");
  }
  holder::ai::AiMessageRepo messages(host.db, &host.fts, nullptr, &host.git);
  holder::model::AiMessage message;
  message.message_id = id;
  message.thread_id = thread.thread_id;
  message.role = "user";
  message.source = "manual_paste";
  message.content = "How do I stew Rhubarb?";
  message.created_at = 1;
  messages.append(message);
  // As an older Holder saved it, twice, and then in Trash.
  const auto save_unencrypted = [&](const std::string& path, const std::string& more) {
    std::ifstream in(root / path, std::ios::binary);
    const std::string raw{std::istreambuf_iterator<char>(in), {}};
    in.close(); // Windows can't replace a file that's still open.
    auto operation = host.git.lock_operation(root);
    host.git.open_for_writing(root);
    host.git.write_file(path, holder::ai::decode_ai_message_file(project, raw) + more);
    host.git.stage_path(path);
    host.git.commit("Update ai message " + id);
  };
  const auto live = holder::core::ai_message_rel_path(id);
  save_unencrypted(live, "");
  save_unencrypted(live, "More Rhubarb.\n");
  messages.trash(id, 5);
  save_unencrypted(holder::core::ai_message_trash_rel_path(id), "");
  if (names) host.add("Rhubarb crumble");
  REQUIRE(everything_in(root.string()).find("stew Rhubarb") != std::string::npos);
  const auto before = commits(root.string());

  use_server(host, new_server(host, "server.git"));
  sync(host);
  const auto sent = everything_in((host.dir / "server.git").string());
  CHECK(sent.find("stew") == std::string::npos);
  CHECK(sent.find("More Rhubarb") == std::string::npos);
  CHECK((sent.find("Add card Rhubarb crumble") != std::string::npos) == names);

  // What each commit says is as it was, and nothing is left uncommitted.
  auto after = commits(root.string());
  REQUIRE(after.size() > before.size());
  after.erase(after.begin(), after.end() - static_cast<std::ptrdiff_t>(before.size()));
  holder::git::GitRepo repo;
  repo.open_existing(root.string());
  int read = 0;
  for (std::size_t i = 0; i < before.size(); ++i) {
    CHECK(after[i].message == before[i].message);
    CHECK(after[i].changed_paths == before[i].changed_paths);
    for (const auto& path : before[i].changed_paths) {
      if (!holder::ai::is_ai_message_path(path)) continue;
      const auto then = repo.read_blob_at(before[i].oid, path);
      const auto now = repo.read_blob_at(after[i].oid, path);
      REQUIRE(then.has_value() == now.has_value());
      if (!then) continue;
      ++read;
      CHECK(holder::ai::is_ai_message_encrypted(*now));
      CHECK(
          holder::ai::decode_ai_message_file(project, *now) ==
          holder::ai::decode_ai_message_file(project, *then)
      );
    }
  }
  CHECK(read >= 4);
  git_repository* opened = nullptr;
  REQUIRE(git_repository_open(&opened, root.string().c_str()) == 0);
  git_status_list* status = nullptr;
  REQUIRE(git_status_list_new(&status, opened, nullptr) == 0);
  CHECK(git_status_list_entrycount(status) == 0);
  git_status_list_free(status);
  git_repository_free(opened);
}
