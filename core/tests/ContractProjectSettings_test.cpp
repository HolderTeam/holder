// What a project's people chose for it, and what Git's own history says without that. Commit
// messages are never encrypted, so everybody who can read the repository can read them.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ManifestBody.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSettings.h"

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

  const auto before = contract::get_card(context, project, crumble);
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
  for (const auto& id : {crumble, pie, child, location, spare, file.resource_id}) {
    CAPTURE(id);
    CHECK_FALSE(any_says(shown, id));
  }
  CHECK(contains(shown, "Add card Rhubarb crumble"));
  CHECK(contains(shown, "Update card Rhubarb fool"));
  CHECK(contains(shown, "Remove storage location Rhubarb drive"));
  CHECK(contains(shown, "Attach Rhubarb recipe.txt"));
  CHECK(contains(shown, "Remove resource Rhubarb recipe, 1950"));
  CHECK(any_says(shown, "Permanently delete card Rhubarb"));
  CHECK(before.title == "Rhubarb fool");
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
