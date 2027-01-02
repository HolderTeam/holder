// Read a project's recovery records page by page and restore them alongside the original.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadRepo.h"
#include "api/Contract.h"
#include "api/RecoverySnapshots.h"
#include "capi/Context.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "identity/IdentityManifest.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "platform/Fs.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "resource/AssetEnvelope.h"
#include "resource/LocationStore.h"
#include "resource/ResourceRepo.h"
#include "resource/ResourceStore.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <holder/holder_api.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
using nlohmann::json;

// Git that fails a commit with a given message, to fail a restore after its project is made.
class Git final : public holder::git::GitOps {
 public:
  std::string fail_commit;

  void open_or_init(const std::filesystem::path& dir) override { real_.open_or_init(dir); }
  void write_file(const std::filesystem::path& path, const std::string& content) override {
    real_.write_file(path, content);
  }
  void stage_path(const std::filesystem::path& path) override { real_.stage_path(path); }
  void stage_paths(const std::vector<std::filesystem::path>& paths) override {
    real_.stage_paths(paths);
  }
  void remove_path(const std::filesystem::path& path) override { real_.remove_path(path); }
  void commit(const std::string& message) override {
    if (message == fail_commit) throw std::runtime_error("commit failed");
    real_.commit(message);
  }
  void set_remote(const std::string& name, const std::string& url) override {
    real_.set_remote(name, url);
  }
  void remove_remote(const std::string& name) override { real_.remove_remote(name); }
  void pull_remote_ff_only(const std::string& name) override { real_.pull_remote_ff_only(name); }
  holder::git::RemoteProbeResult probe_remote(const std::string& name) override {
    return real_.probe_remote(name);
  }
  holder::git::PushResult push_branch(
      const std::string& name,
      const std::string& branch,
      bool upstream
  ) override {
    return real_.push_branch(name, branch, upstream);
  }
  std::filesystem::path repo_dir() const override { return real_.repo_dir(); }

 private:
  holder::git::RealGitOps real_;
};

struct Host {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  Git git;
  holder_context context{db, fts, &git};
  std::string project_id;

  Host() {
    context.projects_root = dir / "projects";
    context.registry_path = dir / "projects.json";
    project_id = make_project("Source").project_id;
  }

  contract::Project make_project(const std::string& name) {
    contract::NewProject request;
    request.name = name;
    request.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    return contract::create_project(context, request);
  }

  std::string card(
      const std::string& title,
      std::optional<std::string> parent = std::nullopt,
      std::optional<double> sort_key = std::nullopt,
      const std::string& content = "body"
  ) {
    contract::NewCard request;
    request.title = title;
    request.content = content;
    request.parent_card_id = std::move(parent);
    request.sort_key = sort_key;
    return contract::create_card(context, project_id, request).card_id;
  }

  void link(
      const std::string& from,
      contract::NewLinkTargetType type,
      const std::string& to,
      const std::string& kind,
      std::optional<std::string> target_project = std::nullopt
  ) {
    contract::NewLink request;
    request.target_type = type;
    request.target_id = to;
    request.kind = kind;
    request.label = kind + " label";
    request.target_project_id = std::move(target_project);
    contract::add_card_link(context, project_id, from, request);
  }

  contract::RecoverySnapshotPage read(
      const std::string& project,
      std::optional<std::string> cursor = std::nullopt,
      std::int32_t limit = 500
  ) {
    return contract::read_recovery_snapshot(context, project, std::move(cursor), limit);
  }

  // Every line of the project's snapshot, read a page at a time.
  std::vector<std::string> lines(const std::string& project, std::int32_t limit = 500) {
    std::vector<std::string> out;
    std::optional<std::string> cursor;
    do {
      auto page = read(project, cursor, limit);
      out.insert(out.end(), page.lines.begin(), page.lines.end());
      cursor = page.next_cursor;
    } while (cursor);
    return out;
  }

  contract::Project restore(
      const std::vector<std::string>& lines,
      const std::string& name = "Restored"
  ) {
    contract::RecoverySnapshotRestore request;
    request.project_name = name;
    request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::Plain;
    for (const auto& line : lines)
      request.snapshot += line + "\n";
    request.commit_message = "Restored from a recovery snapshot";
    return contract::restore_recovery_snapshot(context, request);
  }

  // The project's cards by title.
  std::map<std::string, contract::RecoverySnapshotCard> by_title(const std::string& project) {
    std::map<std::string, contract::RecoverySnapshotCard> out;
    for (auto& card : read(project).cards)
      out.emplace(card.title, std::move(card));
    return out;
  }

  std::size_t project_count() {
    return contract::list_projects(
               context,
               std::nullopt,
               std::nullopt,
               std::nullopt,
               std::nullopt,
               1000,
               0,
               false
    )
        .size();
  }
};

int count_commits(const std::filesystem::path& repo_dir) {
  git_libgit2_init();
  git_repository* repo = nullptr;
  REQUIRE(git_repository_open(&repo, repo_dir.string().c_str()) == 0);
  git_revwalk* walk = nullptr;
  REQUIRE(git_revwalk_new(&walk, repo) == 0);
  int count = 0;
  if (git_revwalk_push_head(walk) == 0) {
    git_oid oid{};
    while (git_revwalk_next(&oid, walk) == 0)
      ++count;
  }
  git_revwalk_free(walk);
  git_repository_free(repo);
  git_libgit2_shutdown();
  return count;
}

// A line's card, to change before restoring it.
json card_of(const std::string& line) { return json::parse(line).at("card"); }

std::string line_of(const json& card) {
  return json{{"format", "holder-recovery-snapshot"}, {"version", 1}, {"card", card}}.dump();
}

json bare_card(
    const std::string& card_id,
    const std::string& title,
    json parent = nullptr,
    double sort_key = 1
) {
  return {
      {"card_id", card_id},
      {"project_id", "source"},
      {"project_name", "Source"},
      {"privacy_mode", "plain"},
      {"title", title},
      {"content", title + " body"},
      {"tags", json::array()},
      {"parent_card_id", parent},
      {"sort_key", sort_key},
      {"created_at", 1},
      {"updated_at", 1},
      {"links", json::array()},
      {"milestones", json::array()},
      {"resources", json::array()},
      {"locations", json::array()}
  };
}

} // namespace

TEST_CASE(
    "A recovery snapshot pages a project's live cards, most recently updated first",
    "[recovery]"
) {
  Host host;
  const auto oldest = host.card("Oldest");
  const auto middle = host.card("Middle");
  const auto newest = host.card("Newest");
  const auto trashed = host.card("Trashed");
  holder::card::CardRepo cards(host.db);
  cards.touch_updated(oldest, 100);
  cards.touch_updated(middle, 200);
  cards.touch_updated(newest, 300);
  contract::trash_card(
      host.context,
      host.project_id,
      trashed,
      contract::TrashCardChildren::Promote
  );

  const auto first = host.read(host.project_id, std::nullopt, 2);
  REQUIRE(first.cards.size() == 2);
  REQUIRE(first.lines.size() == 2);
  REQUIRE(first.cards[0].title == "Newest");
  REQUIRE(first.cards[1].title == "Middle");
  REQUIRE(first.cards[0].content == "body");
  REQUIRE(first.cards[0].project_id == host.project_id);
  REQUIRE(first.cards[0].project_name == "Source");
  REQUIRE(first.cards[0].privacy_mode == contract::RecoverySnapshotCardPrivacyMode::Plain);
  REQUIRE(card_of(first.lines[0]).at("card_id") == newest);
  REQUIRE(first.next_cursor);

  const auto second = host.read(host.project_id, first.next_cursor, 2);
  REQUIRE(second.cards.size() == 1);
  REQUIRE(second.cards[0].title == "Oldest");
  REQUIRE_FALSE(second.next_cursor);

  // A cursor continues only the snapshot of the project it came from.
  const auto other = host.make_project("Other").project_id;
  REQUIRE_THROWS_AS(host.read(other, first.next_cursor, 2), contract::InvalidArgument);
  REQUIRE_THROWS_AS(host.read(host.project_id, std::string("zz"), 2), contract::InvalidArgument);
  REQUIRE_THROWS_AS(host.read("missing-project"), contract::NotFound);

  // Unlike a card listing, a snapshot never leaves out a card whose file is gone.
  const auto root = contract::get_project(host.context, host.project_id).root_path;
  std::filesystem::remove(std::filesystem::path(root) / holder::core::card_rel_path(newest));
  REQUIRE_THROWS_WITH(
      host.read(host.project_id, std::nullopt, 2),
      Catch::Matchers::ContainsSubstring("card content missing")
  );
}

TEST_CASE("Recovery capture stops before reading cards beyond its budget", "[recovery]") {
  Host host;
  const auto later = host.card("Later in the export");
  contract::CardUpdate backdate;
  backdate.overwrite = true;
  backdate.title = "Older card";
  backdate.updated_at = 1000;
  contract::update_card(host.context, host.project_id, later, backdate);
  host.card("Oversized card", std::nullopt, std::nullopt, std::string(2048, 'x'));

  // Both cards are in the first page. Reading the older card would fail,
  // but the bounded capture must reject the newer card before reaching it.
  const auto root = contract::get_project(host.context, host.project_id).root_path;
  REQUIRE(std::filesystem::remove(std::filesystem::path(root) / holder::core::card_rel_path(later))
  );
  REQUIRE_THROWS_AS(
      contract::capture_recovery_snapshot(host.context, host.project_id, 1024),
      std::length_error
  );
}

TEST_CASE(
    "AI credit survives placement, tags, links and a recovery copy until a text edit",
    "[recovery][ai-credit]"
) {
  Host host;
  const auto id = host.project_id;
  const auto parent = host.card("Human");
  const auto created = contract::create_card(
      host.context,
      id,
      {"Leaf mould", "Keep it damp.", {}, {}, {}, {}, true}
  );
  REQUIRE(created.written_by_ai);
  CHECK_FALSE(contract::get_card(host.context, id, parent).written_by_ai);
  contract::CardUpdate placement;
  placement.parent_card_id = parent;
  CHECK(contract::update_card(host.context, id, created.card_id, placement).written_by_ai);
  CHECK(contract::add_card_tag(host.context, id, created.card_id, "garden").written_by_ai);
  host.link(created.card_id, contract::NewLinkTargetType::Card, parent, "ref");
  CHECK(contract::get_card(host.context, id, created.card_id).written_by_ai);
  const auto copy = host.restore(host.read(id).lines);
  const auto page = host.read(copy.project_id);
  REQUIRE(page.cards.size() == 2);
  for (const auto& card : page.cards) {
    const auto restored = contract::get_card(host.context, copy.project_id, card.card_id);
    CHECK(restored.written_by_ai == (card.title == "Leaf mould"));
  }
  contract::CardUpdate change;
  change.overwrite = true;
  change.title = created.title;
  CHECK(contract::update_card(host.context, id, created.card_id, change).written_by_ai);
  change.title = "Compost";
  CHECK_FALSE(contract::update_card(host.context, id, created.card_id, change).written_by_ai);
  change.title = created.title;
  CHECK_FALSE(contract::update_card(host.context, id, created.card_id, change).written_by_ai);
}

TEST_CASE("A recovery snapshot keeps a card's tags", "[recovery]") {
  Host host;
  const auto id = host.card("Tagged", std::nullopt, std::nullopt, "Body #written");
  contract::add_card_tag(host.context, host.project_id, id, "Worms");
  const auto page = host.read(host.project_id, std::nullopt, 10);
  REQUIRE(page.cards.size() == 1);
  CHECK(page.cards[0].tags == std::vector<std::string>{"worms"});
  CHECK(page.cards[0].content == "Body #written");
  CHECK(card_of(page.lines[0]).at("tags") == json::array({"worms"}));

  contract::RecoverySnapshotRestore request;
  request.project_name = "Copy";
  request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::Plain;
  request.snapshot = contract::capture_recovery_snapshot(host.context, host.project_id, 4096);
  request.commit_message = "Restore a copy";
  const auto copy = contract::restore_recovery_snapshot(host.context, request);
  CHECK(host.read(copy.project_id).cards.at(0).tags == std::vector<std::string>{"worms"});
  const auto counts = contract::list_project_tags(host.context, copy.project_id);
  CHECK(counts.size() == 2);
}

TEST_CASE("A captured recovery snapshot is bounded and restores independently", "[recovery]") {
  Host host;
  const auto source = host.card("Source card", std::nullopt, std::nullopt, "Captured body");
  const auto payload = contract::capture_recovery_snapshot(host.context, host.project_id, 4096);
  REQUIRE(payload == host.lines(host.project_id).at(0) + "\n");
  REQUIRE(
      contract::capture_recovery_snapshot(host.context, host.project_id, payload.size()) == payload
  );
  REQUIRE_THROWS_AS(
      contract::capture_recovery_snapshot(host.context, host.project_id, payload.size() - 1),
      std::length_error
  );

  contract::CardUpdate update;
  update.overwrite = true;
  update.content = "Later edit";
  contract::update_card(host.context, host.project_id, source, update);

  contract::RecoverySnapshotRestore request;
  request.project_name = "Offline copy";
  request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::Plain;
  request.snapshot = payload;
  request.commit_message = "Restore an offline copy";
  const auto restored = contract::restore_recovery_snapshot(host.context, request);
  const auto copied = host.read(restored.project_id);
  REQUIRE(copied.cards.size() == 1);
  CHECK(copied.cards.front().card_id != source);
  CHECK(copied.cards.front().content == "Captured body");
  CHECK(host.read(host.project_id).cards.front().content == "Later edit");
}

TEST_CASE(
    "Recovery bundle restore replaces remote placements with verified local assets",
    "[recovery]"
) {
  Host host;
  host.context.data_dir = host.dir;
  host.context.registry_path.clear();
  const auto card = host.card("Card with an attachment");
  const auto assets = host.dir / "bundle-assets";
  std::filesystem::create_directories(assets);
  const auto staged = assets / "payload";
  std::ofstream(staged, std::ios::binary) << "attachment";
  const auto digest = holder::resource::digest_file(staged);
  std::filesystem::rename(staged, assets / digest.sha256);

  holder::model::ResourceBundle source;
  source.resource = {"resource-original", host.project_id, "document", "Notes.txt", {}, 10, 10};
  source.assets.push_back(
      {"asset-original",
       "resource-original",
       "Notes.txt",
       "text/plain",
       digest.byte_size,
       digest.sha256,
       10,
       10,
       {}}
  );
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(source);
  host.link(card, contract::NewLinkTargetType::Resource, "resource-original", "attachment");

  contract::RecoverySnapshotRestore request;
  request.project_name = "Copy with local files";
  request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::Plain;
  request.snapshot = contract::capture_recovery_snapshot(host.context, host.project_id, 4096);
  request.commit_message = "Restore bundled files";
  const auto copy = contract::restore_recovery_bundle(host.context, request, assets.string());
  const auto page = host.read(copy.project_id);
  REQUIRE(page.cards.size() == 1);
  const auto& resource = page.cards.at(0).resources.at(0);
  const auto& asset = resource.assets.at(0);
  const auto& placement = asset.placements.at(0);
  REQUIRE(resource.resource_id != source.resource.resource_id);
  REQUIRE(placement.encoding == contract::RecoverySnapshotPlacementEncoding::Plain);
  REQUIRE(
      page.cards.at(0).locations.at(0).provider ==
      contract::RecoverySnapshotLocationProvider::LocalDirectory
  );
  const auto downloaded = host.dir / "restored-attachment";
  contract::retrieve_asset_file(
      host.context,
      resource.resource_id,
      asset.asset_id,
      placement.placement_id,
      downloaded.string()
  );
  REQUIRE(holder::resource::digest_file(downloaded).sha256 == digest.sha256);

  std::ofstream(assets / digest.sha256, std::ios::binary | std::ios::trunc) << "corrupted!";
  request.project_name = "Broken copy";
  REQUIRE_THROWS_AS(
      contract::restore_recovery_bundle(host.context, request, assets.string()),
      contract::DataCorrupted
  );
  CHECK(
      std::distance(
          std::filesystem::directory_iterator(host.dir / "resource-store"),
          std::filesystem::directory_iterator{}
      ) == 1
  );
  CHECK(
      std::distance(
          std::filesystem::directory_iterator(host.dir / "projects"),
          std::filesystem::directory_iterator{}
      ) == 2
  );
  CHECK(host.by_title(copy.project_id).contains("Card with an attachment"));
}

TEST_CASE("Restoring a letter reconnects every role to the same new person", "[recovery][people]") {
  Host host;
  const auto person = contract::create_identity(host.context, host.project_id);
  const auto card = host.card("Letter");
  host.link(card, contract::NewLinkTargetType::Identity, person.identity_id, "authored_by");
  host.link(card, contract::NewLinkTargetType::Identity, person.identity_id, "mentions");
  host.link(
      host.card("Reply"),
      contract::NewLinkTargetType::Identity,
      person.identity_id,
      "sent_to"
  );
  const auto source = host.by_title(host.project_id).at("Letter");
  REQUIRE(source.links.size() == 2);
  CHECK(source.links.front().target_type == contract::RecoverySnapshotLinkTargetType::Identity);
  CHECK(source.links.front().target_id == person.identity_id);
  auto lines = host.lines(host.project_id, 1);
  REQUIRE(lines.size() == 3);
  CHECK(host.lines(host.project_id, 2) == lines);
  CHECK(json::parse(lines.front()).contains("identity"));
  for (const auto& line : lines)
    CHECK(json::parse(line).at("version") == 2);
  const auto before = host.project_count();
  auto legacy = json::parse(lines.back());
  legacy["version"] = 1;
  REQUIRE_THROWS_AS(host.restore({lines.front(), legacy.dump()}), contract::InvalidArgument);
  auto bad = json::parse(lines.back());
  bad["card"]["links"][0]["target_project_id"] = "another-project";
  REQUIRE_THROWS_AS(host.restore({bad.dump()}), contract::InvalidArgument);
  auto bad_person = json::parse(lines.front());
  bad_person["identity"]["identity_id"] = "invalid-identity";
  REQUIRE_THROWS_AS(host.restore({bad_person.dump()}), contract::InvalidArgument);
  REQUIRE_THROWS_AS(host.restore({lines.front(), lines.front()}), contract::InvalidArgument);
  CHECK(host.project_count() == before);
  std::reverse(lines.begin(), lines.end());
  const auto copy = host.restore(lines);
  const auto copied = host.by_title(copy.project_id);
  const auto& letter = copied.at("Letter");
  const auto& reply = copied.at("Reply");
  REQUIRE(letter.links.size() == 2);
  REQUIRE(reply.links.size() == 1);
  const auto author = letter.links.front().target_id;
  CHECK(author != person.identity_id);
  CHECK(letter.links.back().target_id == author);
  CHECK(reply.links.front().target_id == author);
  const auto links =
      contract::list_identity_backlinks(host.context, copy.project_id, author, false);
  REQUIRE(links.size() == 3);
  std::map<std::string, std::string> roles;
  for (const auto& link : links)
    roles.emplace(link.kind, link.source_id);
  CHECK(roles.at("authored_by") == letter.card_id);
  CHECK(roles.at("mentions") == letter.card_id);
  CHECK(roles.at("sent_to") == reply.card_id);
  REQUIRE_THROWS_AS(
      contract::get_identity(host.context, copy.project_id, person.identity_id),
      contract::NotFound
  );
}

TEST_CASE("A rebuilt and recovered promise follows the original people", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  const auto alice = contract::create_identity(host.context, id).identity_id;
  const auto bob = contract::create_identity(host.context, id).identity_id;
  const auto card = host.card("Discussion");
  host.link(card, contract::NewLinkTargetType::Identity, alice, "mentions");
  using Role = contract::MilestonePersonRole;
  contract::NewMilestone promise;
  promise.people =
      std::vector<contract::MilestonePerson>{{alice, Role::Responsible}, {bob, Role::PromisedTo}};
  contract::add_card_milestone(host.context, id, card, promise);

  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);
  const auto lines = host.lines(id, 1);
  REQUIRE(lines.size() == 3);
  CHECK(host.lines(id, 2) == lines);
  std::string payload;
  for (const auto& line : lines) {
    CHECK(json::parse(line).at("version") == 3);
    payload += line + "\n";
  }
  CHECK(contract::capture_recovery_snapshot(host.context, id, 16384) == payload);

  SECTION("links and roles share the same ID remapping") {
    const auto copy = host.restore(lines).project_id;
    const auto note = host.by_title(copy).at("Discussion");
    REQUIRE(note.links.size() == 1);
    REQUIRE(note.milestones.size() == 1);
    const auto& saved = note.milestones.front();
    CHECK(saved.dates.empty());
    CHECK(saved.resolution.outcome == contract::MilestoneResolutionOutcome::Outstanding);
    REQUIRE(saved.people.size() == 2);
    CHECK(saved.people[0].role == Role::Responsible);
    CHECK(saved.people[0].identity_id == note.links.front().target_id);
    CHECK(saved.people[1].role == Role::PromisedTo);
    CHECK(saved.people[1].identity_id != saved.people[0].identity_id);
    const auto promises = contract::list_identity_milestones(
        host.context,
        copy,
        saved.people[1].identity_id,
        contract::ListIdentityMilestonesRole::PromisedTo,
        saved.people[0].identity_id,
        contract::ListIdentityMilestonesOutcome::Outstanding,
        {},
        {},
        {},
        {},
        {},
        {},
        10,
        {}
    );
    REQUIRE(promises.items.size() == 1);
    CHECK(promises.items.front().card_id == note.card_id);
    for (const auto& person : saved.people) {
      CHECK(person.identity_id != alice);
      CHECK(person.identity_id != bob);
      CHECK(contract::get_identity(host.context, copy, person.identity_id).project_id == copy);
    }
  }

  SECTION("invalid roles cannot silently change a promise") {
    const auto before = host.project_count();
    auto broken = json::parse(lines.back());
    auto& people = broken.at("card").at("milestones").at(0).at("people");
    people.at(1)["role"] = "unknown";
    REQUIRE_THROWS_AS(host.restore({broken.dump()}), contract::InvalidArgument);
    people.at(1) = people.at(0);
    REQUIRE_THROWS_AS(host.restore({broken.dump()}), contract::InvalidArgument);
    broken["version"] = 2;
    REQUIRE_THROWS_AS(host.restore({broken.dump()}), contract::InvalidArgument);
    CHECK(host.project_count() == before);
  }
}

TEST_CASE(
    "Paged recovery keeps its format when a role changes between pages",
    "[recovery][people]"
) {
  // Continue once from the people phase and once from the cards phase.
  for (const int limit : {1, 3}) {
    for (const bool initially_assigned : {false, true}) {
      CAPTURE(limit, initially_assigned);
      Host host;
      const auto& id = host.project_id;
      const auto alice = contract::create_identity(host.context, id);
      contract::create_identity(host.context, id);
      const auto oldest = host.card("Promise");
      const auto middle = host.card("Meeting");
      const auto newest = host.card("Notes");
      std::vector<contract::MilestonePerson> people{
          {alice.identity_id, contract::MilestonePersonRole::Responsible}
      };
      contract::NewMilestone promise;
      if (initially_assigned) promise.people = people;
      const auto saved = contract::add_card_milestone(host.context, id, oldest, promise);
      holder::card::CardRepo cards(host.db);
      cards.touch_updated(oldest, 100);
      cards.touch_updated(middle, 200);
      cards.touch_updated(newest, 300);

      auto page = host.read(id, {}, limit);
      REQUIRE(page.next_cursor);
      auto lines = page.lines;
      contract::MilestoneUpdate change;
      if (initially_assigned) people.clear();
      change.people = people;
      contract::update_card_milestone(host.context, id, oldest, saved.milestone_id, change);
      cards.touch_updated(oldest, 100); // Keep the edited card on a later page.
      while (page.next_cursor) {
        page = host.read(id, page.next_cursor, limit);
        lines.insert(lines.end(), page.lines.begin(), page.lines.end());
      }
      REQUIRE(lines.size() == 5);
      for (const auto& line : lines)
        CHECK(json::parse(line).at("version") == (initially_assigned ? 3 : 2));
      REQUIRE_FALSE(page.cards.empty());
      REQUIRE(page.cards.back().milestones.size() == 1);
      CHECK(page.cards.back().milestones[0].people.empty());
      const auto restored = host.restore(lines);
      CHECK(host.by_title(restored.project_id).size() == 3);
      CHECK(json::parse(host.lines(id).front()).at("version") == (initially_assigned ? 2 : 3));
    }
  }
}

TEST_CASE("Recovery preserves explicit milestone outcomes", "[recovery][milestones]") {
  Host host;
  const auto& id = host.project_id;
  const auto card = host.card("Discussion");
  using Outcome = contract::MilestoneResolutionOutcome;
  contract::NewMilestone promise;
  promise.resolution = contract::MilestoneResolution{Outcome::Cancelled};
  const auto saved = contract::add_card_milestone(host.context, id, card, promise);
  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);
  const auto lines = host.lines(id);
  REQUIRE(lines.size() == 1);
  auto record = json::parse(lines.front());
  REQUIRE(record.at("version") == 4);
  auto& milestone = record.at("card").at("milestones").at(0);
  REQUIRE(milestone.at("outcome") == "cancelled");
  const auto copy = host.restore(lines).project_id;
  const auto restored = host.by_title(copy).at("Discussion");
  REQUIRE(restored.milestones.size() == 1);
  CHECK(restored.milestones.front().resolution.outcome == Outcome::Cancelled);

  SECTION("unsupported, missing and mislabelled outcomes fail before creating a project") {
    const auto before = host.project_count();
    record["version"] = 3;
    CHECK_THROWS_AS(host.restore({record.dump()}), contract::InvalidArgument);
    record["version"] = 4;
    milestone["outcome"] = "unknown";
    CHECK_THROWS_AS(host.restore({record.dump()}), contract::InvalidArgument);
    milestone.erase("outcome");
    CHECK_THROWS_AS(host.restore({record.dump()}), contract::InvalidArgument);
    CHECK(host.project_count() == before);
  }

  SECTION("a paged backup keeps version 4 even after reopening") {
    contract::create_identity(host.context, id);
    host.card("Other");
    auto page = host.read(id, {}, 1);
    REQUIRE(page.next_cursor);
    contract::MilestoneUpdate change;
    change.resolution = contract::MilestoneResolution{Outcome::Outstanding};
    contract::update_card_milestone(host.context, id, card, saved.milestone_id, change);
    auto pages = page.lines;
    while (page.next_cursor) {
      page = host.read(id, page.next_cursor, 1);
      pages.insert(pages.end(), page.lines.begin(), page.lines.end());
    }
    REQUIRE(pages.size() == 3);
    for (const auto& line : pages)
      CHECK(json::parse(line).at("version") == 4);
    CHECK(host.by_title(host.restore(pages).project_id).size() == 2);
    CHECK(json::parse(host.lines(id).front()).at("version") == 2);

    page = host.read(id, {}, 1);
    REQUIRE(page.next_cursor);
    change.resolution = contract::MilestoneResolution{Outcome::Completed};
    contract::update_card_milestone(host.context, id, card, saved.milestone_id, change);
    CHECK_THROWS_AS(host.read(id, page.next_cursor, 2), contract::InvalidArgument);
  }
}

TEST_CASE("Recovery keeps AI cards' types and prompts", "[recovery][ai-cards]") {
  Host host;
  const auto& id = host.project_id;
  const auto thread = host.card("Garden talk");
  const auto reply = host.card("Leaf mould", thread, 1.0, "Pile it up. #compost");
  host.card("Plain");
  const auto page_before = host.read(id, {}, 1);
  REQUIRE(json::parse(page_before.lines.front()).at("version") == 1);

  // As a Holder that makes AI cards writes them.
  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  const auto add_fields = [&](const std::string& card_id, const std::string& fields) {
    const auto path = std::filesystem::path(project.root_path) /
                      holder::core::card_rel_path(card_id);
    std::ifstream in(path, std::ios::binary);
    std::string file{std::istreambuf_iterator<char>(in), {}};
    in.close();
    REQUIRE(file.starts_with("---\n"));
    std::ofstream(path, std::ios::binary) << file.insert(4, fields);
  };
  add_fields(thread, "card_type: thread\n");
  add_fields(
      reply,
      "card_type: ai\nprompted:\n  prompt: How do I make leaf mould?\n  model: gpt\n"
      "  outcome: answered\n"
  );
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);

  const auto lines = host.lines(id, 1);
  REQUIRE(lines.size() == 3);
  for (const auto& line : lines)
    CHECK(json::parse(line).at("version") == 5);

  const auto check_copy = [&](const std::string& copy) {
    const auto cards = host.by_title(copy);
    REQUIRE(cards.size() == 3);
    CHECK(cards.at("Garden talk").card_type == "thread");
    CHECK_FALSE(cards.at("Garden talk").prompted);
    const auto& ai = cards.at("Leaf mould");
    CHECK(ai.card_type == "ai");
    CHECK(ai.parent_card_id == cards.at("Garden talk").card_id);
    REQUIRE(ai.prompted);
    CHECK(ai.prompted->prompt == "How do I make leaf mould?");
    CHECK(ai.prompted->model == "gpt");
    CHECK(ai.prompted->outcome == "answered");
    CHECK_FALSE(ai.prompted->provider);
    CHECK_FALSE(cards.at("Plain").card_type);
    // A tag in a reply is the model's, not the person's.
    CHECK(contract::get_card(host.context, copy, ai.card_id).tags.empty());
    const auto found = holder::index::FtsIndexer(host.db).get_body(ai.card_id);
    CHECK(found == "Pile it up. #compost");
  };
  const auto copy = host.restore(lines).project_id;
  check_copy(copy);
  // The files hold them too, not only the database.
  holder::store::Rebuilder(host.db, &host.fts)
      .rebuild_project(holder::project::ProjectRepo(host.db).get(copy).value());
  check_copy(copy);

  SECTION("a backup of the whole project at once has them") {
    const auto captured = contract::capture_recovery_snapshot(host.context, id, 1 << 20);
    CHECK(captured.find("How do I make leaf mould?") != std::string::npos);
    CHECK(json::parse(captured.substr(0, captured.find('\n'))).at("version") == 5);
  }

  SECTION("a backup begun before there were any says to start again") {
    REQUIRE(page_before.next_cursor);
    CHECK_THROWS_AS(host.read(id, page_before.next_cursor), contract::InvalidArgument);
  }

  SECTION("mislabelled and incomplete lines fail before creating a project") {
    const auto before = host.project_count();
    const auto refused = [&](const auto& change) {
      for (const auto& line : lines) {
        auto row = json::parse(line);
        if (row["card"]["card_type"] != "ai") continue;
        change(row);
        CHECK_THROWS_AS(host.restore({row.dump()}), contract::InvalidArgument);
      }
    };
    refused([](json& row) {
      row["version"] = 4;
    });
    refused([](json& row) {
      row["card"].erase("card_type");
    });
    refused([](json& row) {
      row["card"].erase("prompted");
    });
    refused([](json& row) {
      row["card"]["card_type"] = "";
    });
    refused([](json& row) {
      row["card"]["prompted"].erase("prompt");
    });
    refused([](json& row) {
      row["card"]["prompted"] = "text";
    });
    CHECK(host.project_count() == before);
  }
}

TEST_CASE("A prompt on a card without a type doesn't stop a backup", "[recovery][ai-cards]") {
  // Holder doesn't write one, but somebody editing the file can.
  Host host;
  const auto& id = host.project_id;
  const auto edited = host.card("Edited by hand", std::nullopt, 1.0, "The text");
  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  const auto add_fields = [&](const std::string& card_id, const std::string& fields) {
    const auto path = std::filesystem::path(project.root_path) /
                      holder::core::card_rel_path(card_id);
    std::ifstream in(path, std::ios::binary);
    std::string file{std::istreambuf_iterator<char>(in), {}};
    in.close();
    REQUIRE(file.starts_with("---\n"));
    std::ofstream(path, std::ios::binary) << file.insert(4, fields);
  };
  add_fields(edited, "prompted:\n  prompt: How?\n");
  const bool has_ai_card = GENERATE(false, true);
  INFO("The project also has an AI card: " << has_ai_card);
  if (has_ai_card) add_fields(host.card("Reply"), "card_type: ai\nprompted:\n  prompt: Why?\n");
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);

  const auto lines = host.lines(id, 1);
  CHECK(json::parse(lines.front()).at("version") == (has_ai_card ? 5 : 1));
  CHECK_NOTHROW(contract::capture_recovery_snapshot(host.context, id, 1 << 20));
  const auto card = host.by_title(host.restore(lines).project_id).at("Edited by hand");
  CHECK(card.content == "The text");
  CHECK_FALSE(card.card_type);
  // Only the version for AI cards has room for a prompt.
  CHECK(card.prompted.has_value() == has_ai_card);
}

TEST_CASE(
    "Restoring an AI card points its prompt at the restored resource",
    "[recovery][ai-cards]"
) {
  Host host;
  auto card = bare_card("card-1", "Reply");
  card["card_type"] = "ai";
  card["prompted"] = {
      {"prompt", "What is holder://resource/old-resource about?"},
      {"provider", nullptr},
      {"model", nullptr},
      {"outcome", nullptr},
      {"failure", nullptr},
      {"proposal", nullptr}
  };
  card["resources"] = json::array(
      {{{"resource_id", "old-resource"},
        {"type", "url"},
        {"label", "Page"},
        {"metadata", json::object()},
        {"assets", json::array()},
        {"created_at", 1},
        {"updated_at", 1}}}
  );
  const json line = {{"format", "holder-recovery-snapshot"}, {"version", 5}, {"card", card}};
  const auto restored = host.by_title(host.restore({line.dump()}).project_id).at("Reply");
  REQUIRE(restored.prompted);
  CHECK(restored.prompted->prompt.starts_with("What is holder://resource/"));
  CHECK(restored.prompted->prompt.find("old-resource") == std::string::npos);
}

TEST_CASE("A mistyped person link does not prevent recovery of the card", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto author = records.create(id, 1).identity_id;
  const std::string recipient = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
  records.save(id, {{id, recipient, 2, {}}}, {});
  const auto card = host.card("Letter");
  host.link(card, contract::NewLinkTargetType::Identity, author, "authored_by");
  host.link(card, contract::NewLinkTargetType::Identity, recipient, "sent_to");

  // Reproduce a manual edit to the card file before the snapshot is taken.
  std::string typo;
  SECTION("a name instead of a UUID") { typo = "alice"; }
  SECTION("the recipient's UUID in capitals") { typo = "AAAAAAAA-AAAA-4AAA-8AAA-AAAAAAAAAAAA"; }
  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  const auto path = std::filesystem::path(project.root_path) / holder::core::card_rel_path(card);
  holder::core::RealFs files;
  auto text = files.read_file(path);
  const auto pos = text.find(recipient);
  REQUIRE(pos != std::string::npos);
  files.write_file(path, text.replace(pos, recipient.size(), typo));
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);
  REQUIRE(host.by_title(id).at("Letter").links.size() == 2);

  const auto copy = host.restore(host.lines(id, 1)).project_id;
  const auto restored = host.by_title(copy).at("Letter");
  REQUIRE(restored.links.size() == 1);
  CHECK(restored.links.front().kind == "authored_by");
  CHECK(restored.links.front().target_id != author);
  CHECK(records.get(copy, restored.links.front().target_id));
  CHECK(records.list(copy, {}, "", 10).size() == 2);
}

TEST_CASE("Recovery keeps citations after trash and purge", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto letter = host.card("Letter");
  const auto draft = host.card("Draft");
  const auto notes = host.card("Notes");
  holder::model::Claim fact;
  fact.project_id = id;
  fact.property = "derived_from";
  fact.subject = {"card", letter};
  fact.source = holder::model::ClaimReference{"card", draft};
  fact.value = holder::model::ClaimRelationship{{"card", draft}};
  fact.recorded_at = 10;
  records.add_claim(fact);
  fact.subject = {"card", draft};
  fact.source = holder::model::ClaimReference{"card", notes};
  fact.property = "description";
  fact.value = holder::model::ClaimText{"First draft"};
  const auto about_draft = records.add_claim(fact);
  bool withdrawn = false, purge = false;
  SECTION("source and subject in Trash") {}
  SECTION("withdrawn assertion about a card in Trash") { withdrawn = true; }
  SECTION("permanently deleted source and subject") { purge = true; }
  if (withdrawn) records.withdraw(id, about_draft.claim_id);
  contract::trash_card(host.context, id, draft, contract::TrashCardChildren::Promote);
  if (purge) {
    contract::empty_trash(host.context, id, contract::EmptyTrashType::All);
    REQUIRE_FALSE(holder::card::CardRepo(host.db).get(draft));
  }
  contract::trash_card(host.context, id, notes, contract::TrashCardChildren::Promote);

  const auto copy = host.restore(host.lines(id, 1)).project_id;
  const auto cards = host.by_title(copy);
  REQUIRE(cards.size() == 1);
  const auto claims = records.claims_about(copy, {"card", cards.at("Letter").card_id});
  REQUIRE(claims.size() == 1);
  REQUIRE(claims.front().source);
  const auto missing = *claims.front().source;
  CHECK(missing.object_type == "card");
  CHECK(missing.object_id != draft);
  CHECK_FALSE(holder::card::CardRepo(host.db).get(missing.object_id));
  CHECK(std::get<holder::model::ClaimRelationship>(claims.front().value).target == missing);
  const auto historical = records.claims_about(copy, missing);
  REQUIRE(historical.size() == 1);
  CHECK(historical.front().withdrawn == withdrawn);
  REQUIRE(historical.front().source);
  CHECK(historical.front().source->object_id != notes);
  CHECK(historical.front().source->object_id != missing.object_id);
}

TEST_CASE("Recovery keeps roles after a person's file disappears", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto person = records.create(id, 1).identity_id;
  const auto letter = host.card("Letter");
  host.link(letter, contract::NewLinkTargetType::Identity, person, "authored_by");
  host.link(letter, contract::NewLinkTargetType::Identity, person, "mentions");
  bool has_claim = false;
  SECTION("only the card remains") {}
  SECTION("a claim also refers to the person") {
    holder::model::Claim fact;
    fact.project_id = id;
    fact.subject = {"card", letter};
    fact.asserted_by = person;
    fact.property = "attributed_to";
    fact.value = holder::model::ClaimRelationship{{"identity", person}};
    fact.recorded_at = 10;
    records.add_claim(fact);
    has_claim = true;
  }
  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  REQUIRE(std::filesystem::remove(
      std::filesystem::path(project.root_path) / holder::identity::identity_rel_path(person)
  ));
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);
  REQUIRE_FALSE(records.get(id, person));

  const auto copy = host.restore(host.lines(id)).project_id;
  const auto card = host.by_title(copy).at("Letter");
  REQUIRE(card.links.size() == 2);
  const auto missing = card.links.front().target_id;
  CHECK(missing != person);
  CHECK(card.links.back().target_id == missing);
  CHECK_FALSE(records.get(copy, missing));
  CHECK(records.list(copy, {}, "", 10).empty());
  if (has_claim) {
    const auto claims = records.claims_about(copy, {"card", card.card_id});
    REQUIRE(claims.size() == 1);
    CHECK(claims.front().asserted_by == missing);
    CHECK(
        std::get<holder::model::ClaimRelationship>(claims.front().value).target.object_id == missing
    );
  }
}

TEST_CASE(
    "A partial snapshot keeps a preferred name reference when its claim is absent",
    "[recovery][people]"
) {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto person = records.create(id, 1).identity_id;
  holder::model::Claim name;
  name.project_id = id;
  name.subject = {"identity", person};
  name.property = "known_as";
  name.value = holder::model::ClaimText{"Alex"};
  name.recorded_at = 2;
  const auto chosen = records.add_claim(name).claim_id;
  records.set_preferred_name(id, person, {}, chosen);

  // Android can reach its budget after writing just the first page.
  const auto first = host.read(id, {}, 1);
  REQUIRE(first.next_cursor);
  const auto copy = host.restore(first.lines).project_id;
  const auto people = records.list(copy, {}, "", 10);
  REQUIRE(people.size() == 1);
  REQUIRE(people.front().preferred_name_claim_id);
  const auto& missing = *people.front().preferred_name_claim_id;
  CHECK(missing != chosen);
  CHECK_FALSE(records.get_claim(copy, missing));

  name.corrects = chosen;
  name.source = holder::model::ClaimReference{"claim", chosen};
  const auto correction = records.add_claim(name).claim_id;
  // An existing claim of the wrong kind is inconsistent, unlike an absent one.
  const auto before = host.project_count();
  for (const auto& target : {chosen, correction}) {
    auto damaged = host.lines(id);
    for (auto& line : damaged) {
      auto row = json::parse(line);
      if (!row.contains("claim")) continue;
      auto& claim = row["claim"];
      if (claim["claim_id"] == target) claim["property"] = "alias";
      line = row.dump();
    }
    REQUIRE_THROWS_AS(host.restore(damaged), contract::InvalidArgument);
    CHECK(host.project_count() == before);
  }

  const auto project = holder::project::ProjectRepo(host.db).get(id).value();
  REQUIRE(std::filesystem::remove(
      std::filesystem::path(project.root_path) / holder::identity::claim_rel_path(chosen)
  ));
  holder::store::Rebuilder(host.db, &host.fts).rebuild_project(project);
  const auto restored = host.restore(host.lines(id)).project_id;
  const auto more = records.list(restored, {}, "", 10);
  REQUIRE(more.size() == 1);
  const auto corrections = records.claims_about(restored, {"identity", more.front().identity_id});
  REQUIRE(corrections.size() == 1);
  REQUIRE(corrections.front().source);
  CHECK(corrections.front().corrects == more.front().preferred_name_claim_id);
  CHECK(corrections.front().corrects == corrections.front().source->object_id);
  CHECK(corrections.front().corrects != chosen);
  CHECK(corrections.front().corrects != missing);
}

TEST_CASE("Encrypted recovery carries claims across capture batches", "[recovery][people]") {
  Host host;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (host.dir / "keystore").string());
  contract::NewProject project;
  project.name = "Encrypted people";
  project.privacy_mode = contract::NewProjectPrivacyMode::EncryptedGit;
  const auto id = contract::create_project(host.context, project).project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  std::vector<holder::model::Identity> people;
  for (int i = 0; i < 65; ++i)
    people.push_back({id, holder::identity::uuid_v7(), 10 + i, {}});
  records.save(id, people, {});
  holder::model::Claim name;
  name.project_id = id;
  name.subject = {"identity", people.back().identity_id};
  name.property = "known_as";
  name.value = holder::model::ClaimText{"Private name"};
  name.recorded_at = 100;
  const auto original = records.add_claim(name);
  contract::RecoverySnapshotRestore request;
  request.project_name = "Encrypted copy";
  request.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::EncryptedGit;
  request.commit_message = "Restore encrypted people";
  request.snapshot = contract::capture_recovery_snapshot(host.context, id, 100000);
  CHECK(request.snapshot.find("Private name") != std::string::npos);
  const auto copy = contract::restore_recovery_snapshot(host.context, request);
  CHECK(records.list(copy.project_id, {}, "", 100).size() == people.size());
  const auto found = records.find_by_name(copy.project_id, "Private name");
  REQUIRE(found.size() == 1);
  const auto claims =
      records.claims_about(copy.project_id, {"identity", found.front().identity_id});
  REQUIRE(claims.size() == 1);
  CHECK(claims.front().claim_id != original.claim_id);
  const auto path = std::filesystem::path(copy.root_path) /
                    holder::identity::claim_rel_path(claims.front().claim_id);
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.is_open());
  const std::string stored{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  CHECK(stored.find("Private name") == std::string::npos);
}

TEST_CASE("Recovery reconnects a match to its proposal and evidence", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  const auto a = contract::create_identity(host.context, id).identity_id;
  const auto b = contract::create_identity(host.context, id).identity_id;
  const auto note = host.card("Evidence");
  const contract::ClaimReference source{contract::ClaimReferenceObjectType::Card, note};
  const auto proposal = contract::propose_identity_match(host.context, id, a, {b, source, a});
  const auto decision = contract::decide_identity_match(
      host.context,
      id,
      proposal.claim_id,
      {contract::IdentityMatchReviewDecision::Confirm, source, b}
  );

  auto lines = host.lines(id, 1);
  std::reverse(lines.begin(), lines.end());
  const auto copy = host.restore(lines).project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto people = records.list(copy, {}, "", 10);
  REQUIRE(people.size() == 2);
  const auto group = contract::get_identity_group(host.context, copy, people.front().identity_id);
  CHECK(
      group.identity_ids ==
      std::vector<std::string>{people.front().identity_id, people.back().identity_id}
  );
  REQUIRE(group.matches.size() == 1);
  const auto& match = group.matches.front();
  REQUIRE(match.proposal_ids.size() == 1);
  REQUIRE(match.confirmation_ids.size() == 1);
  const auto proposed = contract::get_claim(host.context, copy, match.proposal_ids.front());
  const auto confirmed = contract::get_claim(host.context, copy, match.confirmation_ids.front());
  CHECK(proposed.claim_id != proposal.claim_id);
  CHECK(confirmed.claim_id != decision.claim_id);
  CHECK(confirmed.subject.object_id == proposed.claim_id);
  CHECK(proposed.subject.object_id != a);
  CHECK(proposed.asserted_by == proposed.subject.object_id);
  CHECK(
      confirmed.asserted_by ==
      std::get<contract::ClaimRelationship>(proposed.value).target.object_id
  );
  REQUIRE(confirmed.source);
  REQUIRE(proposed.source);
  CHECK(confirmed.source->object_id == proposed.source->object_id);
  CHECK(proposed.source->object_id == host.by_title(copy).at("Evidence").card_id);
  contract::withdraw_claim(host.context, copy, confirmed.claim_id);
  CHECK(
      contract::get_identity_group(host.context, copy, people.front().identity_id)
          .identity_ids.size() == 1
  );
  CHECK(contract::get_identity_group(host.context, id, a).identity_ids.size() == 2);
}

TEST_CASE(
    "Recovery reconnects a corrected Resource attribution and its credit",
    "[recovery][people]"
) {
  Host host;
  const auto& id = host.project_id;
  const auto alice = contract::create_identity(host.context, id).identity_id;
  const auto namesake = contract::create_identity(host.context, id).identity_id;
  const auto evidence = host.card("Title page");
  contract::NewResource paper;
  paper.type = "paper";
  paper.label = "Catalogue";
  paper.metadata.emplace()["author"] = {"B. Jones", "A. Smith"};
  const auto resource = contract::create_resource(host.context, id, paper).resource_id;
  contract::NewResourceAttribution match;
  match.identity_id = namesake;
  match.role = contract::NewResourceAttributionRole::Creator;
  match.credit = contract::ResourceCredit{"author", 1, "A. Smith"};
  match.source = contract::ClaimReference{contract::ClaimReferenceObjectType::Card, evidence};
  const auto wrong = contract::add_resource_attribution(host.context, id, resource, match);
  REQUIRE(wrong.source);
  match.identity_id = alice;
  match.replaces = wrong.claim_id;
  match.credit.reset();
  match.source = wrong.source;
  const auto right = contract::add_resource_attribution(host.context, id, resource, match);

  auto lines = host.lines(id, 1);
  std::reverse(lines.begin(), lines.end());
  const auto copy = host.restore(lines).project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto sources = holder::resource::ResourceRepo(host.db).list(copy);
  REQUIRE(sources.size() == 1);
  const auto& restored = sources.front();
  CHECK(restored.resource_id != resource);
  CHECK(restored.metadata == *paper.metadata);
  const auto page =
      contract::list_resource_attributions(host.context, copy, restored.resource_id, {}, 10, {});
  REQUIRE(page.items.size() == 1);
  const auto& assignment = page.items.front();
  CHECK(assignment.claim_id != right.claim_id);
  const auto person = std::get<contract::ClaimRelationship>(assignment.value).target.object_id;
  CHECK(person != alice);
  REQUIRE(records.get(copy, person));
  REQUIRE(assignment.corrects);
  CHECK(*assignment.corrects != wrong.claim_id);
  const auto original = contract::get_claim(host.context, copy, *assignment.corrects);
  CHECK(original.withdrawn);
  REQUIRE(original.source);
  REQUIRE(assignment.source);
  CHECK(original.source->object_id == assignment.source->object_id);
  CHECK(assignment.source->object_id != wrong.source->object_id);
  const auto quote = contract::get_claim(host.context, copy, assignment.source->object_id);
  CHECK(quote.subject.object_id == restored.resource_id);
  CHECK(std::get<contract::ClaimText>(quote.value).text == "A. Smith");
  REQUIRE(quote.source);
  CHECK(quote.source->object_id == host.by_title(copy).at("Title page").card_id);
}

TEST_CASE("Disputed authorship keeps both claims and one shared source", "[recovery][people]") {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto play = host.card("Play");
  const auto editor = records.create(id, 1);
  holder::model::ResourceBundle edition;
  edition.resource = {"resource-original", id, "document", "Folio", {}, 10, 10};
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(edition);
  std::set<std::string> authors, facts;
  for (int i = 0; i < 2; ++i) {
    const auto author = records.create(id, 2 + i);
    authors.insert(author.identity_id);
    holder::model::Claim claim;
    claim.project_id = id;
    claim.subject = {"card", play};
    claim.property = "attributed_to";
    claim.value = holder::model::ClaimRelationship{{"identity", author.identity_id}};
    claim.asserted_by = editor.identity_id;
    claim.source = holder::model::ClaimReference{"resource", "resource-original"};
    claim.recorded_at = 20;
    facts.insert(records.add_claim(claim).claim_id);
  }
  auto lines = host.lines(id, 1);
  std::reverse(lines.begin(), lines.end());
  const auto copy = host.restore(lines).project_id;
  const auto new_play = host.by_title(copy).at("Play").card_id;
  CHECK(new_play != play);
  const auto restored = records.claims_about(copy, {"card", new_play});
  REQUIRE(restored.size() == 2);
  std::set<std::string> targets;
  for (const auto& claim : restored) {
    CHECK_FALSE(facts.contains(claim.claim_id));
    const auto& target = std::get<holder::model::ClaimRelationship>(claim.value).target;
    CHECK_FALSE(authors.contains(target.object_id));
    REQUIRE(records.get(copy, target.object_id));
    targets.insert(target.object_id);
    REQUIRE(claim.asserted_by);
    CHECK(*claim.asserted_by != editor.identity_id);
    REQUIRE(records.get(copy, *claim.asserted_by));
    CHECK(claim.asserted_by == restored.front().asserted_by);
    REQUIRE(claim.source);
    CHECK(claim.source == restored.front().source);
    CHECK(claim.source->object_id != "resource-original");
  }
  CHECK(targets.size() == 2);
  const auto sources = holder::resource::ResourceRepo(host.db).list(copy);
  REQUIRE(sources.size() == 1);
  CHECK(sources.front().resource_id == restored.front().source->object_id);

  holder::resource::ResourceStore(host.db, nullptr, &host.git).remove("resource-original");
  const auto second = host.restore(host.lines(id, 1)).project_id;
  const auto second_play = host.by_title(second).at("Play").card_id;
  const auto citations = records.claims_about(second, {"card", second_play});
  REQUIRE(citations.size() == 2);
  REQUIRE(citations.front().source);
  CHECK(citations.front().source == citations.back().source);
  const auto missing = citations.front().source->object_id;
  CHECK(missing != "resource-original");
  CHECK_FALSE(holder::resource::ResourceRepo(host.db).get(missing));
}

TEST_CASE(
    "A project with no cards retains namesakes and historical choices",
    "[recovery][people]"
) {
  Host host;
  const auto& id = host.project_id;
  holder::identity::IdentityStore records(host.db, &host.git);
  const auto unknown = records.create(id, 10);
  for (int i = 0; i < 2; ++i) {
    const auto person = records.create(id, 11 + i);
    holder::model::Claim name;
    name.project_id = id;
    name.subject = {"identity", person.identity_id};
    name.property = "known_as";
    name.value = holder::model::ClaimText{"Alex"};
    name.recorded_at = 20;
    const auto first = records.add_claim(name);
    records.set_preferred_name(id, person.identity_id, {}, first.claim_id);
    if (i == 0) {
      records.withdraw(id, first.claim_id);
      name.corrects = first.claim_id;
      name.source = holder::model::ClaimReference{"claim", first.claim_id};
      records.add_claim(name);
    }
  }
  const auto lines = host.lines(id, 1);
  REQUIRE(lines.size() == 6);
  CHECK(host.lines(id, 2) == lines);
  CHECK(host.lines(id, 5) == lines);
  std::string expected;
  for (const auto& line : lines)
    expected += line + "\n";
  CHECK(contract::capture_recovery_snapshot(host.context, id, expected.size()) == expected);
  CHECK_THROWS_AS(
      contract::capture_recovery_snapshot(host.context, id, expected.size() - 1),
      std::length_error
  );
  auto shuffled = lines;
  std::reverse(shuffled.begin(), shuffled.end());
  const auto copy = host.restore(shuffled).project_id;
  CHECK(records.list(copy, {}, "", 10).size() == 3);
  CHECK_FALSE(records.get(copy, unknown.identity_id));
  const auto namesakes = records.find_by_name(copy, "Alex");
  REQUIRE(namesakes.size() == 2);
  int corrections = 0;
  for (const auto& person : namesakes) {
    REQUIRE(person.preferred_name_claim_id);
    const auto chosen = records.get_claim(copy, *person.preferred_name_claim_id);
    REQUIRE(chosen);
    CHECK(chosen->subject.object_id == person.identity_id);
    for (const auto& fact : records.claims_about(copy, chosen->subject)) {
      if (!fact.corrects) continue;
      CHECK(fact.corrects == chosen->claim_id);
      REQUIRE(fact.source);
      CHECK(fact.source->object_id == chosen->claim_id);
      CHECK(chosen->withdrawn);
      ++corrections;
    }
  }
  CHECK(corrections == 1);
  const auto count = host.project_count();
  const auto first = host.read(id, {}, 1);
  REQUIRE(first.next_cursor);
  CHECK_THROWS_AS(host.read(copy, first.next_cursor, 1), contract::InvalidArgument);
  auto damaged = lines;
  auto bad = json::parse(damaged.back());
  bad["claim"]["asserted_by"] = "malformed";
  damaged.back() = bad.dump();
  CHECK_THROWS_AS(host.restore(damaged), contract::InvalidArgument);
  bad = json::parse(lines.back());
  bad["claim"]["project_id"] = copy;
  damaged.back() = bad.dump();
  CHECK_THROWS_AS(host.restore(damaged), contract::InvalidArgument);
  CHECK(host.project_count() == count);
}

TEST_CASE(
    "Restoring a recovery snapshot keeps the card tree, links, milestones and resources",
    "[recovery]"
) {
  Host host;
  const auto root = host.card("Root", std::nullopt, 1.0);
  const auto second_root = host.card("Second root", std::nullopt, 2.0);
  const auto child_b = host.card("Child B", root, 20.0);
  const auto child_a = host.card("Child A", root, 10.0);
  const auto grandchild =
      host.card("Grandchild", child_a, 5.0, "![notes](holder://resource/resource-original)");

  holder::model::Location location{
      "location-original",
      host.project_id,
      "Files",
      "local_directory",
      {{"path", "/files"}},
      10,
      10
  };
  holder::resource::LocationStore(host.db, nullptr, &host.git).put(location);
  holder::model::ResourceBundle bundle;
  bundle.resource =
      {"resource-original", host.project_id, "document", "Notes.pdf", {{"pages", {"4"}}}, 10, 10};
  bundle.assets.push_back(
      {"asset-original",
       "resource-original",
       "Notes.pdf",
       "application/pdf",
       4,
       std::string(64, 'a'),
       10,
       10,
       {{"placement-original",
         "asset-original",
         "location-original",
         "remote/notes",
         "holder_asset_v1",
         40,
         std::string(64, 'b'),
         10}}}
  );
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(bundle);

  host.link(grandchild, contract::NewLinkTargetType::Resource, "resource-original", "attachment");
  host.link(grandchild, contract::NewLinkTargetType::Card, second_root, "related");
  host.link(grandchild, contract::NewLinkTargetType::Card, child_b, "elsewhere", "project-2");
  host.link(grandchild, contract::NewLinkTargetType::Card, "absent-card", "offline", "project-3");
  contract::NewMilestone milestone;
  milestone.dates = {{"due", "2026-11-02", std::nullopt}};
  milestone.kind = "Deadline";
  milestone.description = "ship it";
  contract::add_card_milestone(host.context, host.project_id, grandchild, milestone);

  const auto source = host.by_title(host.project_id);
  const auto& read_grandchild = source.at("Grandchild");
  REQUIRE(read_grandchild.parent_card_id == child_a);
  REQUIRE(read_grandchild.sort_key == 5.0);
  REQUIRE(read_grandchild.links.size() == 4);
  REQUIRE(read_grandchild.resources.size() == 1);
  REQUIRE(read_grandchild.resources[0].assets[0].placements[0].object_key == "remote/notes");
  REQUIRE(
      read_grandchild.resources[0].assets[0].placements[0].encoding ==
      contract::RecoverySnapshotPlacementEncoding::HolderAssetV1
  );
  REQUIRE(read_grandchild.locations.size() == 1);
  REQUIRE(read_grandchild.locations[0].configuration.at("path") == "/files");
  REQUIRE(read_grandchild.milestones.size() == 1);

  // Children's lines come before their parents', as a page newest first can put them.
  auto lines = host.lines(host.project_id, 2);
  REQUIRE(lines.size() == 5);
  std::reverse(lines.begin(), lines.end());
  const auto restored = host.restore(lines);
  REQUIRE(restored.project_id != host.project_id);
  REQUIRE(restored.name == "Restored");
  REQUIRE(restored.privacy_mode == contract::ProjectPrivacyMode::Plain);
  // The project's own commit, one each for the storage location and the resource, as their stores
  // make, and one for every card.
  REQUIRE(count_commits(restored.root_path) == 4);

  const auto cards = host.by_title(restored.project_id);
  REQUIRE(cards.size() == 5);
  for (const auto& [title, card] : cards) {
    REQUIRE(card.card_id != source.at(title).card_id);
    REQUIRE(card.sort_key == source.at(title).sort_key);
    REQUIRE(card.created_at == source.at(title).created_at);
  }
  REQUIRE_FALSE(cards.at("Root").parent_card_id);
  REQUIRE_FALSE(cards.at("Second root").parent_card_id);
  REQUIRE(cards.at("Child A").parent_card_id == cards.at("Root").card_id);
  REQUIRE(cards.at("Child B").parent_card_id == cards.at("Root").card_id);
  const auto& copy = cards.at("Grandchild");
  REQUIRE(copy.parent_card_id == cards.at("Child A").card_id);

  // The card tree as list_cards sees it, siblings in order.
  const auto children = contract::list_cards(
      host.context,
      restored.project_id,
      contract::ListCardsParent{cards.at("Root").card_id},
      std::nullopt,
      contract::ListCardsOrder::SortKeyAsc,
      10,
      std::nullopt,
      false,
      false,
      std::nullopt
  );
  REQUIRE(children.items.size() == 2);
  REQUIRE(children.items[0].title == "Child A");
  REQUIRE(children.items[1].title == "Child B");

  std::map<std::string, contract::RecoverySnapshotLink> links;
  for (const auto& link : copy.links)
    links.emplace(link.kind, link);
  REQUIRE(links.size() == 4);
  REQUIRE(links.at("related").target_id == cards.at("Second root").card_id);
  REQUIRE(links.at("related").label == "related label");
  REQUIRE_FALSE(links.at("related").target_project_id);
  REQUIRE(links.at("elsewhere").target_id == child_b);
  REQUIRE(links.at("elsewhere").target_project_id == "project-2");
  REQUIRE(links.at("offline").target_id == "absent-card");
  REQUIRE(links.at("offline").target_project_id == "project-3");

  const auto& resource_id = links.at("attachment").target_id;
  REQUIRE(resource_id != "resource-original");
  REQUIRE(copy.content == "![notes](holder://resource/" + resource_id + ")");
  REQUIRE(copy.resources.size() == 1);
  const auto& resource = copy.resources[0];
  REQUIRE(resource.resource_id == resource_id);
  REQUIRE(resource.label == "Notes.pdf");
  REQUIRE(resource.metadata.at("pages") == std::vector<std::string>{"4"});
  REQUIRE(resource.assets[0].asset_id != "asset-original");
  const auto& placement = resource.assets[0].placements[0];
  REQUIRE(placement.placement_id != "placement-original");
  REQUIRE(placement.object_key == "remote/notes");
  REQUIRE(placement.stored_sha256 == std::string(64, 'b'));
  REQUIRE(copy.locations.size() == 1);
  REQUIRE(copy.locations[0].location_id == placement.location_id);
  REQUIRE(placement.location_id != "location-original");
  REQUIRE(copy.locations[0].name == "Files");

  REQUIRE(copy.milestones.size() == 1);
  REQUIRE(copy.milestones[0].kind == "Deadline");
  REQUIRE(copy.milestones[0].description == "ship it");
  REQUIRE(copy.milestones[0].dates[0].date == "2026-11-02");
}

TEST_CASE(
    "Restore makes a card whose parent is not in the snapshot a root, and breaks a parent loop",
    "[recovery]"
) {
  Host host;
  const auto restored = host.restore({
      line_of(bare_card("orphan", "Orphan", "not-restored")),
      line_of(bare_card("loop-a", "Loop A", "loop-b")),
      line_of(bare_card("loop-b", "Loop B", "loop-c")),
      line_of(bare_card("loop-c", "Loop C", "loop-a")),
      line_of(bare_card("self", "Self", "self")),
  });
  const auto cards = host.by_title(restored.project_id);
  REQUIRE(cards.size() == 5);
  REQUIRE_FALSE(cards.at("Orphan").parent_card_id);
  REQUIRE_FALSE(cards.at("Self").parent_card_id);
  // Exactly one card of the loop becomes a root; the other two keep their parents.
  int roots = 0;
  for (const char* title : {"Loop A", "Loop B", "Loop C"})
    roots += cards.at(title).parent_card_id ? 0 : 1;
  REQUIRE(roots == 1);
}

TEST_CASE("Restore refuses a snapshot it cannot read and leaves no project behind", "[recovery]") {
  Host host;
  const auto before = host.project_count();
  const auto good = line_of(bare_card("card-1", "Card"));

  auto future = json::parse(good);
  future["version"] = 6;
  auto other_format = json::parse(good);
  other_format["format"] = "something-else";
  auto missing_field = bare_card("card-1", "Card");
  missing_field.erase("sort_key");
  auto bad_tag = bare_card("card-1", "Card");
  bad_tag["tags"] = json::array({"two words"});
  auto bad_date = bare_card("card-1", "Card");
  bad_date["milestones"] = json::array(
      {{{"dates", json::array({{{"role", "due"}, {"date", "2026-13-40"}}})},
        {"kind", nullptr},
        {"description", nullptr}}}
  );
  auto stray_placement = bare_card("card-1", "Card");
  stray_placement["resources"] = json::array(
      {{{"resource_id", "resource-1"},
        {"type", "document"},
        {"label", "Doc"},
        {"metadata", json::object()},
        {"created_at", 1},
        {"updated_at", 1},
        {"assets",
         json::array(
             {{{"asset_id", "asset-1"},
               {"original_filename", "doc"},
               {"media_type", "text/plain"},
               {"byte_size", 1},
               {"plaintext_sha256", "aa"},
               {"created_at", 1},
               {"updated_at", 1},
               {"placements",
                json::array(
                    {{{"placement_id", "placement-1"},
                      {"location_id", "not-in-snapshot"},
                      {"object_key", "key"},
                      {"encoding", "plain"},
                      {"stored_byte_size", 1},
                      {"stored_sha256", "aa"},
                      {"created_at", 1}}}
                )}}}
         )}}}
  );

  for (const auto& lines : std::vector<std::vector<std::string>>{
           {"not json"},
           {future.dump()},
           {other_format.dump()},
           {line_of(missing_field)},
           {line_of(bad_tag)},
           {line_of(bad_date)},
           {line_of(stray_placement)},
           {good, good},
       }) {
    REQUIRE_THROWS_AS(host.restore(lines), contract::InvalidArgument);
  }
  REQUIRE(host.project_count() == before);
}

TEST_CASE("Restore removes the new project when writing the cards fails", "[recovery]") {
  Host host;
  const auto before = host.project_count();
  const auto file = host.dir / "snapshot.jsonl";
  {
    std::ofstream output(file, std::ios::binary);
    output << line_of(bare_card("card-1", "Card")) << '\n';
    REQUIRE(output.good());
  }
  host.git.fail_commit = "Restore project recovery snapshot";
  REQUIRE_THROWS(contract::restore_recovery_snapshot_file(
      host.context,
      file.string(),
      "Restored",
      std::nullopt
  ));
  REQUIRE(host.project_count() == before);
  // Nothing is left under the projects directory but the source project.
  REQUIRE(
      std::distance(
          std::filesystem::directory_iterator(host.context.projects_root),
          std::filesystem::directory_iterator()
      ) == 1
  );
}

TEST_CASE(
    "Failed restore retains its original error when database cleanup also fails",
    "[recovery][cleanup-fallback]"
) {
  Host host;
  const auto original =
      host.card("Untouched source", std::nullopt, std::nullopt, "Keep source body");
  const auto before = host.project_count();
  const auto source_lines = host.lines(host.project_id);
  host.git.fail_commit = "Restored from a recovery snapshot";
  host.db.exec("CREATE TRIGGER reject_project_delete BEFORE DELETE ON projects "
               "BEGIN SELECT RAISE(ABORT, 'database cleanup denied'); END;");
  REQUIRE_THROWS_WITH(
      host.restore({line_of(bare_card("card-1", "Card"))}),
      Catch::Matchers::ContainsSubstring("commit failed")
  );
  CHECK(host.project_count() == before + 1);
  CHECK(host.lines(host.project_id) == source_lines);
  CHECK(contract::get_card(host.context, host.project_id, original).content == "Keep source body");
  // Filesystem compensation still runs if SQLite refuses the metadata removal.
  CHECK(
      std::distance(
          std::filesystem::directory_iterator(host.context.projects_root),
          std::filesystem::directory_iterator()
      ) == 1
  );
  host.db.exec("DROP TRIGGER reject_project_delete;");
  const auto remaining = contract::list_projects(
      host.context,
      std::nullopt,
      std::nullopt,
      std::nullopt,
      std::nullopt,
      1000,
      0,
      false
  );
  bool removed = false;
  for (const auto& item : remaining) {
    if (item.project_id == host.project_id) continue;
    CHECK_FALSE(std::filesystem::exists(item.root_path));
    contract::delete_project(host.context, item.project_id);
    removed = true;
  }
  CHECK(removed);
  CHECK(host.project_count() == before);
}

TEST_CASE("Restore writes a large snapshot as one commit", "[recovery]") {
  Host host;
  std::vector<std::string> lines;
  for (int i = 0; i < 2000; ++i) {
    // Every tenth card is a root; the rest are its children.
    const auto parent = i % 10 == 0 ? json(nullptr) : json("card-" + std::to_string(i - i % 10));
    lines.push_back(
        line_of(bare_card("card-" + std::to_string(i), "Card " + std::to_string(i), parent, i))
    );
  }
  const auto restored = host.restore(lines);
  REQUIRE(host.lines(restored.project_id).size() == 2000);
  REQUIRE(count_commits(restored.root_path) == 2);
}

TEST_CASE(
    "Generated recovery snapshots preserve nested records through paging and restore",
    "[capi][recovery]"
) {
  Host host;
  const auto root = host.card("Parent");
  const auto child = host.card("Child", root, 7.0, "![notes](holder://resource/resource-original)");
  const auto trashed = host.card("Trashed");
  contract::trash_card(
      host.context,
      host.project_id,
      trashed,
      contract::TrashCardChildren::Promote
  );
  holder::resource::LocationStore(host.db, nullptr, &host.git)
      .put(
          {"location-original",
           host.project_id,
           "Files",
           "local_directory",
           {{"path", "/files"}},
           10,
           20}
      );
  holder::model::ResourceBundle bundle;
  bundle.resource = {
      "resource-original",
      host.project_id,
      "document",
      "Notes.pdf",
      {{"pages", {"4", "5"}}},
      10,
      20
  };
  bundle.assets.push_back(
      {"asset-original",
       "resource-original",
       "Notes.pdf",
       "application/pdf",
       4,
       std::string(64, 'a'),
       10,
       20,
       {{"placement-original",
         "asset-original",
         "location-original",
         "remote/notes",
         "holder_asset_v1",
         40,
         std::string(64, 'b'),
         10}}}
  );
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(bundle);
  host.link(child, contract::NewLinkTargetType::Resource, "resource-original", "attachment");
  host.link(child, contract::NewLinkTargetType::Card, root, "related");
  contract::NewMilestone milestone;
  milestone.dates = {{"due", "2026-11-02", std::nullopt}};
  milestone.kind = "Deadline";
  milestone.description = "ship it";
  contract::add_card_milestone(host.context, host.project_id, child, milestone);

  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  holder_error* error = nullptr;
  std::string cursor;
  std::string snapshot;
  const int32_t limit = 1;
  const holder_recovery_snapshot_card* read_child = nullptr;
  std::set<std::string> seen;
  do {
    const holder_recovery_snapshot_page* page = nullptr;
    REQUIRE(
        holder_read_recovery_snapshot(
            &host.context,
            host.project_id.c_str(),
            cursor.empty() ? nullptr : cursor.c_str(),
            &limit,
            arena.get(),
            &page,
            &error
        ) == HOLDER_OK
    );
    REQUIRE(error == nullptr);
    REQUIRE(page->cards.count == 1);
    REQUIRE(page->lines.count == 1);
    const auto& card = page->cards.items[0];
    REQUIRE(seen.insert(card.card_id).second);
    REQUIRE(std::string(card.project_id) == host.project_id);
    REQUIRE(std::string(card.project_name) == "Source");
    REQUIRE(card.privacy_mode == HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_PLAIN);
    REQUIRE(json::parse(page->lines.items[0])["card"]["card_id"] == card.card_id);
    snapshot += std::string(page->lines.items[0]) + "\n";
    if (card.card_id == child) read_child = &card;
    cursor = page->next_cursor ? page->next_cursor : "";
    REQUIRE(seen.size() <= 2);
  } while (!cursor.empty());
  REQUIRE(seen == std::set<std::string>{root, child});
  REQUIRE(read_child != nullptr);
  REQUIRE(std::string(read_child->parent_card_id) == root);
  REQUIRE(read_child->sort_key == 7.0);
  REQUIRE(read_child->links.count == 2);
  REQUIRE(read_child->milestones.count == 1);
  const auto& due = read_child->milestones.items[0];
  REQUIRE(std::string(due.kind) == "Deadline");
  REQUIRE(std::string(due.description) == "ship it");
  REQUIRE(due.dates.count == 1);
  REQUIRE(std::string(due.dates.items[0].date) == "2026-11-02");
  REQUIRE(read_child->locations.count == 1);
  const auto& location = read_child->locations.items[0];
  REQUIRE(location.provider == HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_LOCAL_DIRECTORY);
  REQUIRE(location.configuration.count == 1);
  REQUIRE(std::string(location.configuration.items[0].key) == "path");
  REQUIRE(std::string(location.configuration.items[0].values) == "/files");
  REQUIRE(read_child->resources.count == 1);
  const auto& resource = read_child->resources.items[0];
  REQUIRE(std::string(resource.resource_id) == "resource-original");
  REQUIRE(resource.metadata.count == 1);
  REQUIRE(resource.metadata.items[0].values.count == 2);
  REQUIRE(std::string(resource.metadata.items[0].values.items[1]) == "5");
  REQUIRE(resource.assets.count == 1);
  const auto& asset = resource.assets.items[0];
  REQUIRE(std::string(asset.original_filename) == "Notes.pdf");
  REQUIRE(asset.byte_size == 4);
  REQUIRE(asset.placements.count == 1);
  REQUIRE(
      asset.placements.items[0].encoding ==
      HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_HOLDER_ASSET_V1
  );
  REQUIRE(asset.placements.items[0].stored_byte_size == 40);
  REQUIRE(std::string(asset.placements.items[0].stored_sha256) == std::string(64, 'b'));

  holder_recovery_snapshot_restore request{};
  request.project_name = "Restored through C";
  request.privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN;
  request.snapshot = snapshot.c_str();
  request.commit_message = "Recover saved cards";
  const holder_project* restored = nullptr;
  REQUIRE(
      holder_restore_recovery_snapshot(&host.context, &request, arena.get(), &restored, &error) ==
      HOLDER_OK
  );
  REQUIRE(error == nullptr);
  REQUIRE(std::string(restored->project_id) != host.project_id);
  REQUIRE(std::string(restored->name) == "Restored through C");
  const auto cards = host.by_title(restored->project_id);
  REQUIRE(cards.size() == 2);
  const auto& copy = cards.at("Child");
  REQUIRE(copy.card_id != child);
  REQUIRE(copy.parent_card_id == cards.at("Parent").card_id);
  REQUIRE(copy.resources.size() == 1);
  REQUIRE(copy.resources[0].resource_id != "resource-original");
  REQUIRE(copy.content == "![notes](holder://resource/" + copy.resources[0].resource_id + ")");
  REQUIRE(copy.resources[0].assets[0].placements[0].location_id == copy.locations[0].location_id);
  REQUIRE(copy.milestones[0].description == "ship it");
  // Original arena-backed nested records survive subsequent calls.
  REQUIRE(std::string(asset.original_filename) == "Notes.pdf");
}

TEST_CASE(
    "Generated recovery rejects corrupt snapshots without creating projects",
    "[capi][recovery]"
) {
  Host host;
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  auto record = json::parse(line_of(bare_card("card-1", "Card")));
  SECTION("future version") { record["version"] = 3; }
  SECTION("wrong format") { record["format"] = "other"; }
  SECTION("missing required field") { record["card"].erase("sort_key"); }
  SECTION("unknown privacy mode") { record["card"]["privacy_mode"] = "unknown"; }
  SECTION("card is not an object") { record["card"] = json::array(); }
  SECTION("nonstring title") { record["card"]["title"] = 12; }
  SECTION("empty identity") { record["card"]["card_id"] = ""; }
  SECTION("empty parent") { record["card"]["parent_card_id"] = ""; }
  SECTION("fractional timestamp") { record["card"]["created_at"] = 1.5; }
  SECTION("overflowed timestamp") {
    record["card"]["updated_at"] = std::numeric_limits<unsigned long long>::max();
  }
  SECTION("invalid sort key") { record["card"]["sort_key"] = "first"; }
  SECTION("links are not an array") { record["card"]["links"] = json::object(); }
  SECTION("unsupported link type") {
    record["card"]["links"] = json::array({{{"target_type", "unknown"}}});
  }
  SECTION("unsupported location provider") {
    record["card"]["locations"] = json::array(
        {{{"location_id", "location-1"}, {"name", "Files"}, {"provider", "unknown"}}}
    );
  }
  SECTION("location configuration is not an object") {
    record["card"]["locations"] = json::array(
        {{{"location_id", "location-1"},
          {"name", "Files"},
          {"provider", "local_directory"},
          {"configuration", 3}}}
    );
  }
  SECTION("location configuration values are not strings") {
    record["card"]["locations"] = json::array(
        {{{"location_id", "location-1"},
          {"name", "Files"},
          {"provider", "local_directory"},
          {"configuration", {{"path", 3}}}}}
    );
  }
  SECTION("resource metadata is not an object") {
    record["card"]["resources"] = json::array(
        {{{"resource_id", "resource-1"}, {"type", "document"}, {"label", "Notes"}, {"metadata", 3}}}
    );
  }
  SECTION("resource metadata values are not arrays") {
    record["card"]["resources"] = json::array(
        {{{"resource_id", "resource-1"},
          {"type", "document"},
          {"label", "Notes"},
          {"metadata", {{"pages", "4"}}}}}
    );
  }
  SECTION("resource metadata array contains a nonstring") {
    record["card"]["resources"] = json::array(
        {{{"resource_id", "resource-1"},
          {"type", "document"},
          {"label", "Notes"},
          {"metadata", {{"pages", {4}}}}}}
    );
  }
  // A valid first record must not be partially restored when a later record is corrupt.
  const auto text = line_of(bare_card("valid-card", "Valid first record")) + "\n" + record.dump();
  holder_recovery_snapshot_restore request{};
  request.project_name = "Must not exist";
  request.privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN;
  request.snapshot = text.c_str();
  request.commit_message = "Rejected restore";
  const auto before = host.project_count();
  const holder_project* restored = nullptr;
  holder_error* error = nullptr;
  const auto status =
      holder_restore_recovery_snapshot(&host.context, &request, arena.get(), &restored, &error);
  const std::unique_ptr<holder_error, decltype(&holder_error_destroy)> owned_error(
      error,
      holder_error_destroy
  );
  REQUIRE(status == HOLDER_ERROR_INVALID_ARGUMENT);
  REQUIRE(error != nullptr);
  REQUIRE(std::string(holder_error_message(error)).size() > 0);
  REQUIRE(restored == nullptr);
  REQUIRE(host.project_count() == before);
}

TEST_CASE(
    "Generated encrypted recovery snapshots restore readable cards and drop unrestorable AI links",
    "[capi][recovery-variants]"
) {
  Host host;
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (host.dir / "keystore").string());
  contract::NewProject project_request;
  project_request.name = "Encrypted source";
  project_request.privacy_mode = contract::NewProjectPrivacyMode::EncryptedGit;
  const auto source = contract::create_project(host.context, project_request);
  host.project_id = source.project_id;
  const auto card =
      host.card("Private notes", std::nullopt, std::nullopt, "Private recovery body — café");
  holder::model::AiThread thread;
  thread.thread_id = "snapshot-thread";
  thread.project_id = source.project_id;
  thread.title = "Conversation";
  thread.created_at = thread.updated_at = 10;
  holder::ai::AiThreadRepo(host.db).create(thread);
  holder::model::AiMessage message;
  message.message_id = "snapshot-message";
  message.thread_id = thread.thread_id;
  message.role = "user";
  message.source = "manual";
  message.content = "Message";
  message.created_at = 11;
  holder::ai::AiMessageRepo(host.db, &host.fts).append(message);
  host.link(card, contract::NewLinkTargetType::AiThread, thread.thread_id, "conversation");
  host.link(card, contract::NewLinkTargetType::AiMessage, message.message_id, "citation");
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  holder_error* error = nullptr;
  const holder_recovery_snapshot_page* page = nullptr;
  REQUIRE(
      holder_read_recovery_snapshot(
          &host.context,
          source.project_id.c_str(),
          nullptr,
          nullptr,
          arena.get(),
          &page,
          &error
      ) == HOLDER_OK
  );
  REQUIRE(error == nullptr);
  REQUIRE(page->cards.count == 1);
  const auto& saved = page->cards.items[0];
  REQUIRE(saved.privacy_mode == HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_ENCRYPTED_GIT);
  REQUIRE(std::string(saved.content) == "Private recovery body — café");
  REQUIRE(saved.links.count == 2);
  std::set<holder_recovery_snapshot_link_target_type> kinds;
  for (size_t i = 0; i < saved.links.count; ++i)
    kinds.insert(saved.links.items[i].target_type);
  REQUIRE(
      kinds ==
      std::set<holder_recovery_snapshot_link_target_type>{
          HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_THREAD,
          HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_MESSAGE
      }
  );
  REQUIRE(page->lines.count == 1);
  REQUIRE(json::parse(page->lines.items[0])["card"]["privacy_mode"] == "encrypted_git");
  holder_recovery_snapshot_restore restore{};
  restore.project_name = "Recovered encrypted notes";
  restore.privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_ENCRYPTED_GIT;
  restore.snapshot = page->lines.items[0];
  restore.commit_message = "Recover private notes";
  const holder_project* restored = nullptr;
  REQUIRE(
      holder_restore_recovery_snapshot(&host.context, &restore, arena.get(), &restored, &error) ==
      HOLDER_OK
  );
  REQUIRE(restored->privacy_mode == HOLDER_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT);
  REQUIRE(std::string(restored->project_id) != source.project_id);
  const auto cards = host.by_title(restored->project_id);
  REQUIRE(cards.size() == 1);
  const auto& copy = cards.at("Private notes");
  REQUIRE(copy.card_id != card);
  REQUIRE(copy.content == "Private recovery body — café");
  REQUIRE(copy.links.empty());
  const auto path = std::filesystem::path(restored->root_path) /
                    holder::core::card_rel_path(copy.card_id);
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.is_open());
  const std::string stored{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  REQUIRE(stored.find("Private recovery body") == std::string::npos);
  REQUIRE(stored.find("Private notes") == std::string::npos);
}

TEST_CASE(
    "Generated recovery preserves cloud declarations and plain asset placements without network access",
    "[capi][recovery-variants]"
) {
  Host host;
  std::string provider;
  holder_recovery_snapshot_location_provider expected{};
  SECTION("S3 compatible") {
    provider = "s3_compatible";
    expected = HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_S3_COMPATIBLE;
  }
  SECTION("Google Drive") {
    provider = "google-drive";
    expected = HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_GOOGLE_DRIVE;
  }
  const auto card = host.card("Attachment");
  holder::resource::LocationStore(host.db, nullptr, &host.git)
      .put(
          {"portable-location",
           host.project_id,
           "Cloud files",
           provider,
           {{"folder", "portable-folder"}},
           10,
           20}
      );
  holder::model::ResourceBundle bundle;
  bundle.resource = {"portable-resource", host.project_id, "document", "Notes.txt", {}, 10, 20};
  bundle.assets.push_back(
      {"portable-asset",
       "portable-resource",
       "Notes.txt",
       "text/plain",
       4,
       std::string(64, 'a'),
       10,
       20,
       {{"portable-placement",
         "portable-asset",
         "portable-location",
         "object/notes",
         "plain",
         4,
         std::string(64, 'a'),
         10}}}
  );
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(bundle);
  host.link(card, contract::NewLinkTargetType::Resource, "portable-resource", "attachment");
  contract::NewMilestone milestone;
  milestone.dates = {{"due", std::nullopt, std::string("2026-11-02T12:30:00Z")}};
  contract::add_card_milestone(host.context, host.project_id, card, milestone);
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  holder_error* error = nullptr;
  const holder_recovery_snapshot_page* page = nullptr;
  REQUIRE(
      holder_read_recovery_snapshot(
          &host.context,
          host.project_id.c_str(),
          nullptr,
          nullptr,
          arena.get(),
          &page,
          &error
      ) == HOLDER_OK
  );
  REQUIRE(error == nullptr);
  REQUIRE(page->cards.count == 1);
  const auto& saved = page->cards.items[0];
  REQUIRE(saved.locations.count == 1);
  REQUIRE(saved.locations.items[0].provider == expected);
  REQUIRE(saved.resources.count == 1);
  REQUIRE(saved.resources.items[0].assets.count == 1);
  const auto& asset = saved.resources.items[0].assets.items[0];
  REQUIRE(asset.placements.count == 1);
  REQUIRE(asset.placements.items[0].encoding == HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_PLAIN);
  REQUIRE(saved.milestones.count == 1);
  REQUIRE(saved.milestones.items[0].dates.count == 1);
  REQUIRE(saved.milestones.items[0].dates.items[0].date == nullptr);
  REQUIRE(std::string(saved.milestones.items[0].dates.items[0].datetime) == "2026-11-02T12:30:00Z");
  holder_recovery_snapshot_restore request{};
  request.project_name = "Portable cloud restore";
  request.privacy_mode = HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN;
  request.snapshot = page->lines.items[0];
  request.commit_message = "Restore declarations";
  const holder_project* restored = nullptr;
  REQUIRE(
      holder_restore_recovery_snapshot(&host.context, &request, arena.get(), &restored, &error) ==
      HOLDER_OK
  );
  const auto cards = host.by_title(restored->project_id);
  REQUIRE(cards.size() == 1);
  const auto& copy = cards.at("Attachment");
  REQUIRE(copy.locations.size() == 1);
  REQUIRE(copy.locations[0].configuration.at("folder") == "portable-folder");
  REQUIRE(
      copy.resources[0].assets[0].placements[0].encoding ==
      contract::RecoverySnapshotPlacementEncoding::Plain
  );
  REQUIRE(copy.milestones[0].dates[0].datetime == "2026-11-02T12:30:00Z");
}

TEST_CASE(
    "Generated recovery refuses unknown persisted record types instead of dropping them",
    "[capi][recovery-corruption]"
) {
  Host host;
  const auto card = host.card("Attachment");
  holder::resource::LocationStore(host.db, nullptr, &host.git)
      .put({"location-1", host.project_id, "Files", "local_directory", {{"path", "/files"}}, 10, 10}
      );
  holder::model::ResourceBundle bundle;
  bundle.resource = {"resource-1", host.project_id, "document", "Notes", {}, 10, 10};
  bundle.assets.push_back(
      {"asset-1",
       "resource-1",
       "Notes",
       "text/plain",
       1,
       std::string(64, 'a'),
       10,
       10,
       {{"placement-1", "asset-1", "location-1", "notes", "plain", 1, std::string(64, 'a'), 10}}}
  );
  holder::resource::ResourceStore(host.db, nullptr, &host.git).put(bundle);
  host.link(card, contract::NewLinkTargetType::Resource, "resource-1", "attachment");
  std::string repair;
  SECTION("unknown storage provider") {
    host.db.exec("UPDATE storage_locations SET provider='future-provider';");
    repair = "UPDATE storage_locations SET provider='local_directory';";
  }
  SECTION("unknown asset encoding") {
    host.db.exec("UPDATE asset_placements SET encoding='future-encoding';");
    repair = "UPDATE asset_placements SET encoding='plain';";
  }
  SECTION("unknown link target type") {
    host.db.exec("UPDATE card_links SET to_type='future-target';");
    repair = "UPDATE card_links SET to_type='resource';";
  }
  SECTION("unknown persisted project privacy mode") {
    // Model a database from an unsupported writer: normal writes cannot bypass
    // this CHECK constraint. Readers must reject it rather than export plaintext
    // under a guessed privacy mode.
    host.db.exec("PRAGMA ignore_check_constraints=ON;");
    host.db.exec("UPDATE projects SET privacy_mode='future-privacy';");
    host.db.exec("PRAGMA ignore_check_constraints=OFF;");
    repair = "UPDATE projects SET privacy_mode='plain';";
    REQUIRE_THROWS_AS(contract::get_project(host.context, host.project_id), contract::Error);
  }
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  const holder_recovery_snapshot_page* page = nullptr;
  holder_error* error = nullptr;
  REQUIRE(
      holder_read_recovery_snapshot(
          &host.context,
          host.project_id.c_str(),
          nullptr,
          nullptr,
          arena.get(),
          &page,
          &error
      ) == HOLDER_ERROR_RUNTIME
  );
  const std::unique_ptr<holder_error, decltype(&holder_error_destroy)> owned_error(
      error,
      holder_error_destroy
  );
  REQUIRE(error != nullptr);
  REQUIRE(std::string(holder_error_message(error)).find("unknown") != std::string::npos);
  REQUIRE(page == nullptr);
  host.db.exec(repair);
  error = nullptr;
  REQUIRE(
      holder_read_recovery_snapshot(
          &host.context,
          host.project_id.c_str(),
          nullptr,
          nullptr,
          arena.get(),
          &page,
          &error
      ) == HOLDER_OK
  );
  REQUIRE(error == nullptr);
  REQUIRE(page->cards.count == 1);
  REQUIRE(page->cards.items[0].resources.count == 1);
}

TEST_CASE("A backup says which commits it belongs to", "[contract][recovery]") {
  Host host;
  const auto root = holder::project::ProjectRepo(host.db).get(host.project_id)->root_path;
  const auto server = host.dir / "server.git";
  git_repository* bare = nullptr;
  REQUIRE(git_repository_init(&bare, server.generic_string().c_str(), 1) == 0);
  git_repository_free(bare);
  holder::git::GitRepo repo;
  repo.open_existing(root);
  const auto push = [&](holder::git::GitRepo& from) {
    REQUIRE(from.push_branch("origin", "", true).status == holder::git::PushStatus::Pushed);
  };

  host.card("First");
  host.card("Second");
  const auto local = host.read(host.project_id);
  CHECK(local.commit == repo.head_oid());
  CHECK_FALSE(local.synced_commit);

  repo.set_remote("origin", server.generic_string());
  push(repo);
  const auto synced = repo.head_oid();
  const auto first = host.read(host.project_id, std::nullopt, 1);
  CHECK(first.commit == synced);
  CHECK(first.synced_commit == synced);

  // Saved, and another device's change fetched, before the next page is read.
  host.card("Third");
  const auto saved = repo.head_oid();
  git_repository* cloned = nullptr;
  const auto other = host.dir / "other";
  REQUIRE(
      git_clone(
          &cloned,
          server.generic_string().c_str(),
          other.generic_string().c_str(),
          nullptr
      ) == 0
  );
  git_repository_free(cloned);
  holder::git::GitRepo tablet;
  tablet.open_or_init(other);
  tablet.write_file("from-the-tablet.txt", "hello");
  tablet.stage_path("from-the-tablet.txt");
  tablet.commit("From the tablet");
  push(tablet);
  repo.fetch_remote("origin");
  auto page = host.read(host.project_id, first.next_cursor, 1);
  CHECK(page.commit == saved);
  CHECK(page.synced_commit == synced);

  // A pull that was interrupted is undone first.
  static_cast<void>(repo.merge_remote_taking_theirs_for_conflicts(
      "origin",
      *saved,
      repo.fetched_remote_oid_hex("origin")
  ));
  REQUIRE(repo.head_oid() != saved);
  page = host.read(host.project_id);
  CHECK(repo.head_oid() == saved);
  CHECK(page.commit == saved);
  CHECK(page.synced_commit == synced);

  // Once that has synced, its commit is still in the history of every device.
  holder::project::ProjectRepo(host.db)
      .update_git_remote(host.project_id, server.generic_string(), 1);
  holder::git::RealGitOps real;
  REQUIRE(holder::sync::run_project_sync(
              host.db,
              &host.fts,
              real,
              host.project_id,
              {.pull = true, .push = false, .branch = "", .now = 1}
  )
              .succeeded());
  push(repo);
  tablet.pull_remote_ff_only("origin");
  CHECK(tablet.head_contains_commit(*page.commit));
  page = host.read(host.project_id);
  CHECK(page.commit == repo.head_oid());
  CHECK(page.synced_commit == repo.head_oid());

  // Something that no commit has can't be vouched for. The rest still can.
  std::ofstream(std::filesystem::path(root) / "cards" / "stray.md") << "stray";
  page = host.read(host.project_id);
  CHECK_FALSE(page.commit);
  CHECK(page.synced_commit == repo.head_oid());
  CHECK(page.cards.size() == 3);
}
