#include "core_test_helpers.h"

#if __has_include(<catch2/generators/catch_generators.hpp>)
#include <catch2/generators/catch_generators.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardPaths.h"
#include "card/CardStore.h"
#include "card/LinkRepo.h"
#include "git/CommitAuthor.h"
#include "git/GitOps.h"
#include "identity/IdentityManifest.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "project/ProjectSyncRepo.h"
#include "project/Rebuilder.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {
using namespace holder;
using namespace holder::identity;
using namespace holder::model;
namespace fs = std::filesystem;

// Separate checkouts and projections. Only the test key store and bare remote are shared.
struct Device {
  explicit Device(const fs::path& root)
      : db(test::open_db_with_schema(root.string() + ".db")) {
    project.root_path = root.string();
  }

  sync::ProjectSyncResult run(bool pull, bool push) {
    return sync::run_project_sync(
        db,
        &fts,
        git,
        project.project_id,
        {.pull = pull, .push = push, .branch = "", .now = ++now}
    );
  }

  void push() {
    const auto result = run(false, true);
    INFO(result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  }

  PullChanges pull() {
    const auto result = run(true, false);
    INFO(result.pull.error_message.value_or(""));
    REQUIRE(result.succeeded());
    return result.pull.changes;
  }

  std::string head() const {
    git::GitRepo repo;
    repo.open_existing(project.root_path);
    return repo.head_oid().value();
  }

  Claim record(
      const Identity& person,
      const std::string& property,
      const std::string& text,
      std::optional<ClaimReference> source = {},
      std::optional<std::string> corrects = {}
  ) {
    Claim claim;
    claim.project_id = project.project_id;
    claim.subject = {"identity", person.identity_id};
    claim.property = property;
    claim.value = ClaimText{text};
    claim.recorded_at = ++now;
    claim.source = source;
    claim.corrects = corrects;
    return people.add_claim(claim);
  }

  void select(const Identity& person, const Claim& name) {
    people.set_preferred_name(
        project.project_id,
        person.identity_id,
        person.preferred_name_claim_id,
        name.claim_id
    );
  }

  std::string blob(const std::string& path) { return git.read_blob_at(head(), path).value(); }

  // Simulate a change by a different writer, including a damaged record.
  void replace(const std::string& path, const std::string& text) {
    git.write_file(
        path,
        project.project_key_id
            ? privacy::encrypt_project_blob(project.project_id, *project.project_key_id, text)
            : text
    );
    git.stage_path(path);
    git.commit("Replace one test record");
  }

  Project project;
  platform::Db db;
  index::FtsIndexer fts{db};
  git::RealGitOps git;
  IdentityStore people{db, &git};
  card::CardStore cards{db, &fts, nullptr, &git};
  long long now = 10;
};

struct TwoDevices {
  fs::path dir = test::make_temp_dir();
  test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  Device laptop{dir / "laptop"};
  Device phone{dir / "phone"};

  explicit TwoDevices(bool encrypted) {
    fs::create_directories(dir / "keys");
    const auto remote = (dir / "remote.git").string();
    git_repository* bare = nullptr;
    REQUIRE(git_repository_init(&bare, remote.c_str(), 1) == 0);
    git_repository_free(bare);
    auto& shared = laptop.project;
    shared.name = "People";
    shared.privacy_mode = encrypted ? "encrypted_git" : "plain";
    shared.git_remote_url = remote;
    shared = project::ProjectStore(laptop.db, &laptop.git).create(shared, uuid_v4, std::nullopt);
    const auto root = phone.project.root_path;
    phone.project = shared;
    phone.project.root_path = root;
    project::ProjectRepo(phone.db).create(phone.project);
  }

  void share() {
    laptop.push();
    REQUIRE(phone.pull().empty());
    REQUIRE(phone.head() == laptop.head());
  }

  // The resolving device publishes the result. Both devices must then be at the
  // same commit, even after another pull and a full rebuild from their files.
  void converge() {
    const auto resolved = laptop.head();
    laptop.push();
    for (auto* device : {&phone, &laptop}) {
      REQUIRE(device->pull().empty());
      REQUIRE(device->head() == resolved);
      store::Rebuilder(device->db, &device->fts).rebuild_project(device->project);
      const auto stored = project::ProjectRepo(device->db).get(device->project.project_id);
      REQUIRE(stored);
      CHECK(stored->root_path == device->project.root_path);
      CHECK(device->head() == resolved);
    }
  }
};

TEST_CASE("Two devices keep independent evidence and namesakes on sync", "[sync][identities]") {
  const bool encrypted = GENERATE(false, true);
  TwoDevices devices(encrypted);
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  const auto name = laptop.record(alice, "known_as", "Alice");
  laptop.select(alice, name);
  const auto selected = laptop.people.get(id, alice.identity_id);
  devices.share();
  REQUIRE(phone.people.get(id, alice.identity_id) == selected);
  REQUIRE(phone.people.get_claim(id, name.claim_id) == name);
  const auto add_source = [&](Device& device, const std::string& title) {
    Card card;
    card.project_id = id;
    card.card_id = uuid_v4();
    card.title = title;
    card.created_at = card.updated_at = 2;
    device.cards.create(card, "Notes");
    return ClaimReference{"card", card.card_id};
  };
  const auto one = laptop.record(alice, "met_in", "Bristol", add_source(laptop, "Conference"));
  const auto two = phone.record(alice, "met_in", "Birmingham", add_source(phone, "Diary"));
  const auto first = laptop.people.create(id, 3);
  const auto second = phone.people.create(id, 3);
  laptop.record(first, "known_as", "Alex");
  phone.record(second, "known_as", "Alex");
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(device->people.claims_about(id, name.subject).size() == 3);
    for (const auto* fact : {&one, &two}) {
      CHECK(device->people.get_claim(id, fact->claim_id) == *fact);
      CHECK(device->cards.get(fact->source->object_id));
      const auto bytes = device->blob(claim_rel_path(fact->claim_id));
      CHECK((bytes.find(std::get<ClaimText>(fact->value).text) == std::string::npos) == encrypted);
    }
    const auto namesakes = device->people.find_by_name(id, "Alex");
    REQUIRE(namesakes.size() == 2);
    CHECK(first.identity_id != second.identity_id);
    CHECK(device->people.get(id, first.identity_id) == first);
    CHECK(device->people.get(id, second.identity_id) == second);
  }
}

TEST_CASE(
    "History on another device refreshes author claims and preferred names",
    "[sync][identities][history]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto person = [&] {
    git::CommitAuthorScope author([](const std::string&) {
      return git::CommitAuthor{"Bob", "2+bob@users.noreply.github.com"};
    });
    return laptop.people.create(id, 1);
  }();
  // No account provider is present when either device reads the commit.
  const auto observed = contract::list_git_authors(here, id, 1, {}).items.front();
  REQUIRE(observed.email == "2+bob@users.noreply.github.com");
  const auto display = laptop.record(person, "known_as", "Robert");
  laptop.select(person, display);
  const auto mapping = contract::confirm_git_author(
      here,
      id,
      {person.identity_id, observed.name, observed.email, {}, {}, {}}
  );
  const auto original = [&]() {
    const auto page = contract::list_project_history(there, id, 50, {}, {});
    const auto row =
        std::ranges::find(page.activities, observed.oid, &contract::ProjectActivity::oid);
    REQUIRE(row != page.activities.end());
    CHECK(row->author.email == observed.email);
    CHECK(row->author.name == observed.name);
    REQUIRE(row->author.attribution);
    const auto directory = contract::list_git_contributors(there, id, 50, {});
    CHECK(directory.head_oid == phone.head());
    REQUIRE_FALSE(directory.next_cursor);
    const auto group = std::ranges::find_if(directory.items, [&](const auto& item) {
      return std::ranges::any_of(item.authors, [&](const auto& author) {
        return author.name == observed.name && author.email == observed.email;
      });
    });
    REQUIRE(group != directory.items.end());
    CHECK(group->identity_id == row->author.attribution->identity_id);
    CHECK(group->display_name == row->author.attribution->display_name);
    return *row->author.attribution;
  };
  devices.converge();
  const auto match = original();
  CHECK(match.state == contract::HistoryAttributionState::Resolved);
  CHECK(match.identity_id == person.identity_id);
  CHECK(match.display_name == "Robert");
  const auto renamed = laptop.record(person, "known_as", "Bob");
  laptop.select(laptop.people.get(id, person.identity_id).value(), renamed);
  devices.share();
  CHECK(original().display_name == "Bob");
  contract::withdraw_claim(here, id, mapping.claim_id);
  devices.share();
  const auto unknown = original();
  CHECK(unknown.state == contract::HistoryAttributionState::Unknown);
  CHECK_FALSE(unknown.identity_id);
  CHECK_FALSE(unknown.display_name);
}

TEST_CASE(
    "Two devices share evidence of credit but choose future credit independently",
    "[sync][identities][history]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  using Preview = contract::GetMyCommitAuthorPreview;
  using Choice = contract::MyCommitAuthorChoiceMode;
  const auto alice = laptop.people.create(id, 1);
  const auto proposal = contract::get_my_commit_author(here, id, Preview::Pseudonym);
  const auto alias = contract::set_my_commit_author(
      here,
      id,
      {{}, Choice::Pseudonym, proposal.name, proposal.email}
  );
  laptop.record(alice, "known_as", "Alice");
  contract::confirm_git_author(
      here,
      id,
      {alice.identity_id, alias.name, alias.email, {}, {}, alice.identity_id}
  );
  devices.share();
  CHECK_FALSE(contract::get_my_commit_author(there, id, Preview::Current).revision);
  const auto directory = [&](holder_context& context) {
    return contract::list_git_contributors(context, id, 50, {}).items.front();
  };
  CHECK(directory(there).identity_id == alice.identity_id);
  // Bob on the second checkout doesn't inherit Alice's preference.
  const auto bob =
      contract::set_my_commit_author(there, id, {{}, Choice::Custom, "Bob", "bob@example.org"});
  phone.people.create(id, 2);
  phone.push();
  laptop.pull();
  CHECK(directory(here).authors.front().email == bob.email);
  CHECK_FALSE(directory(here).identity_id);
  CHECK(contract::get_my_commit_author(here, id, Preview::Current).email == alias.email);
  // Alice can explicitly reuse the published pair on another device.
  contract::set_my_commit_author(
      there,
      id,
      {bob.revision, Choice::Custom, alias.name, alias.email}
  );
  phone.record(alice, "known_as", "Ally");
  phone.push();
  laptop.pull();
  devices.converge();
  for (auto* context : {&here, &there}) {
    const auto group = directory(*context);
    CHECK(group.identity_id == alice.identity_id);
    CHECK(group.commit_count == 3);
    CHECK(group.authors.front().email == alias.email);
  }
}

TEST_CASE(
    "Reviewing several Git authors and correcting a person survives sync and rebuild",
    "[sync][identities][history]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  using Choice = contract::MyCommitAuthorChoiceMode;
  const auto pin =
      [&](std::optional<std::string> revision, const std::string& name, const std::string& email) {
        return contract::set_my_commit_author(here, id, {revision, Choice::Custom, name, email})
            .revision;
      };
  auto revision = pin({}, "Bob", "bob@example.org");
  const auto carol = laptop.people.create(id, 1);
  const auto original = laptop.head();
  revision = pin(revision, "Robert", "work@example.org");
  laptop.record(carol, "known_as", "Carol");
  revision = pin(revision, "Alice", "alice@example.org");
  const auto alice = laptop.people.create(id, 2);
  contract::set_my_identity(here, id, {{}, alice.identity_id});

  using ActionKind = contract::GitAuthorReviewAction;
  contract::GitAuthorReview review;
  review.action = ActionKind::Link;
  review.expected_head_oid = laptop.head();
  review.authors = {{"Bob", "bob@example.org", {}}, {"Robert", "work@example.org", {}}};
  review.new_name = "Bob";
  review.asserted_by = alice.identity_id;
  const auto saved = contract::apply_git_author_review(here, id, review);
  REQUIRE(saved.changes.size() == 3);
  const auto& bob = saved.changes[0].subject.object_id;
  const auto& mistake = saved.changes[1];
  devices.share();
  CHECK(contract::resolve_git_author(there, id, "Bob", "bob@example.org", 1).identity_id == bob);
  review.action = ActionKind::Correct;
  review.expected_head_oid = laptop.head();
  review.authors = {{"Bob", "bob@example.org", {mistake.claim_id}}};
  review.new_name.reset();
  review.identity_id = carol.identity_id;
  review.previous_claim_id = mistake.claim_id;
  const auto corrected = contract::apply_git_author_review(here, id, review);
  REQUIRE(corrected.changes.size() == 2);
  devices.converge();
  for (auto* context : {&here, &there}) {
    const auto revised = contract::get_claim(*context, id, corrected.changes.back().claim_id);
    REQUIRE(revised.corrects == mistake.claim_id);
    const auto prior = contract::get_claim(*context, id, *revised.corrects);
    CHECK(prior.withdrawn);
    CHECK(prior.subject.object_id == bob);
    CHECK(prior.asserted_by == alice.identity_id);
    const auto history = contract::list_project_history(*context, id, 50, {}, {});
    const auto entry =
        std::ranges::find(history.activities, original, &contract::ProjectActivity::oid);
    REQUIRE(entry != history.activities.end());
    REQUIRE(entry->author.attribution);
    CHECK(entry->author.attribution->identity_id == carol.identity_id);
    const auto directory = contract::list_git_contributors(*context, id, 50, {});
    for (const auto& pair : review.authors) {
      const auto group = std::ranges::find_if(directory.items, [&](const auto& item) {
        return item.authors.front().email == pair.email;
      });
      REQUIRE(group != directory.items.end());
      CHECK(group->identity_id == entry->author.attribution->identity_id);
    }
    CHECK(
        contract::resolve_git_author(*context, id, "Robert", "work@example.org", 1).identity_id ==
        bob
    );
  }
  CHECK(contract::get_my_identity(here, id).identity_id == alice.identity_id);
  CHECK(
      contract::get_my_commit_author(here, id, contract::GetMyCommitAuthorPreview::Current)
          .revision == revision
  );
}

TEST_CASE(
    "Withdrawing a contributor account preserves Git credit after sync",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto bob = contract::create_identity(here, id).identity_id;
  contract::confirm_git_author(here, id, {bob, "Bob", "bob@example.org", {}, {}, {}});
  const auto claim = contract::add_claim(
      here,
      id,
      {{contract::ClaimReferenceObjectType::Identity, bob},
       "account",
       contract::ClaimAccount{
           contract::ClaimAccountKind::Account,
           "github",
           "github.com",
           contract::ClaimAccountIdentifierType::Id,
           "42"
       },
       {},
       {},
       {},
       {}}
  );
  devices.converge();
  const auto linked = contract::list_contributor_accounts(there, id, 100, 10, {});
  REQUIRE(linked.items.size() == 1);
  CHECK(linked.items.front().claim_id == claim.claim_id);
  contract::withdraw_claim(here, id, claim.claim_id);
  devices.converge();
  CHECK(contract::list_contributor_accounts(there, id, 100, 10, {}).items.empty());
  CHECK(contract::resolve_git_author(there, id, "Bob", "bob@example.org", 100).identity_id == bob);
}

TEST_CASE("Git authorship and its withdrawal survive sync and rebuild", "[sync][identities]") {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto bob = contract::create_identity(here, id).identity_id;
  const auto saved = contract::confirm_git_author(
      here,
      id,
      {bob, "Bob", "2+bob@users.noreply.github.com", {}, {}, bob}
  );
  devices.converge();
  const auto resolve = [&](holder_context& device) {
    return contract::resolve_git_author(device, id, "Bob", "2+bob@users.noreply.github.com", 42);
  };
  const auto match = resolve(there);
  REQUIRE(match.identity_id == bob);
  CHECK(match.claim_ids == std::vector<std::string>{saved.claim_id});
  const auto page = contract::list_git_author_claims(there, id, bob, 1, {});
  REQUIRE(page.items.size() == 1);
  CHECK(page.items.front().claim_id == saved.claim_id);
  const auto head = phone.head();
  const auto observed = contract::list_git_authors(there, id, 1, {});
  REQUIRE(observed.items.size() == 1);
  CHECK(observed.items.front().oid == head);
  CHECK(phone.head() == head);
  contract::withdraw_claim(here, id, saved.claim_id);
  devices.converge();
  for (auto* device : {&here, &there}) {
    const auto gone = resolve(*device);
    CHECK(gone.state == contract::GitAuthorResolutionState::Unknown);
    CHECK_FALSE(gone.identity_id);
    CHECK(gone.claim_ids.empty());
    CHECK(contract::get_claim(*device, id, saved.claim_id).withdrawn);
    CHECK(contract::list_git_author_claims(*device, id, {}, 1, {}).items.empty());
  }
}

TEST_CASE(
    "Opposite decisions on two devices leave a disputed match after sync",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto a = laptop.people.create(id, 1).identity_id;
  const auto b = laptop.people.create(id, 2).identity_id;
  const auto proposal = contract::propose_identity_match(here, id, a, {b, {}, a});
  devices.share();

  using Decision = contract::IdentityMatchReviewDecision;
  using State = contract::IdentityMatchState;
  const auto yes =
      contract::decide_identity_match(here, id, proposal.claim_id, {Decision::Confirm, {}, a});
  const auto no =
      contract::decide_identity_match(there, id, proposal.claim_id, {Decision::Decline, {}, b});
  REQUIRE(contract::get_identity_group(here, id, a).identity_ids.size() == 2);
  REQUIRE(contract::get_identity_group(there, id, a).identity_ids.size() == 1);
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* context : {&here, &there}) {
    const auto group = contract::get_identity_group(*context, id, b);
    CHECK(group.identity_ids == std::vector<std::string>{b});
    REQUIRE(group.matches.size() == 1);
    const auto& pair = group.matches.front();
    CHECK(pair.state == State::Disputed);
    CHECK(pair.proposal_ids == std::vector<std::string>{proposal.claim_id});
    CHECK(pair.confirmation_ids == std::vector<std::string>{yes.claim_id});
    CHECK(pair.decline_ids == std::vector<std::string>{no.claim_id});
    CHECK(contract::get_claim(*context, id, no.claim_id).asserted_by == b);
  }

  contract::withdraw_claim(here, id, no.claim_id);
  devices.share();
  REQUIRE(contract::get_identity_group(there, id, b).identity_ids.size() == 2);
  contract::withdraw_claim(here, id, proposal.claim_id);
  devices.converge();
  const auto split = contract::get_identity_group(there, id, b);
  CHECK(split.identity_ids == std::vector<std::string>{b});
  CHECK(split.matches.empty());
  CHECK(contract::get_claim(there, id, yes.claim_id).asserted_by == a);
}

TEST_CASE(
    "Resource credits and their corrections follow a project across devices",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1).identity_id;
  const auto namesake = laptop.people.create(id, 2).identity_id;
  contract::NewResource paper;
  paper.type = "paper";
  paper.label = "Catalogue";
  paper.metadata.emplace()["author"] = {"A. Smith", "B. Jones"};
  const auto resource = contract::create_resource(here, id, paper).resource_id;

  contract::NewResourceAttribution match;
  match.identity_id = namesake;
  match.role = contract::NewResourceAttributionRole::Creator;
  match.credit = contract::ResourceCredit{"author", 0, "A. Smith"};
  const auto original = contract::add_resource_attribution(here, id, resource, match);
  REQUIRE(original.source);
  devices.share();
  REQUIRE(contract::list_identity_attributions(there, id, namesake, {}, 10, {}).items.size() == 1);

  match.identity_id = alice;
  match.replaces = original.claim_id;
  match.credit.reset();
  match.source = original.source;
  const auto fixed = contract::add_resource_attribution(here, id, resource, match);
  devices.share();
  const auto check = [&](holder_context& context) {
    const auto saved = contract::list_resource_attributions(context, id, resource, {}, 10, {});
    REQUIRE(saved.items.size() == 1);
    CHECK(saved.items.front().claim_id == fixed.claim_id);
    CHECK(saved.items.front().corrects == original.claim_id);
    CHECK(contract::get_claim(context, id, original.claim_id).withdrawn);
    REQUIRE(saved.items.front().source);
    const auto quote = contract::get_claim(context, id, saved.items.front().source->object_id);
    CHECK(std::get<contract::ClaimText>(quote.value).text == "A. Smith");
    CHECK(contract::list_identity_attributions(context, id, namesake, {}, 10, {}).items.empty());
    REQUIRE(contract::list_identity_attributions(context, id, alice, {}, 10, {}).items.size() == 1);
    CHECK(contract::get_resource(context, id, resource).metadata == *paper.metadata);
  };
  check(there);
  devices.converge();
  check(here);
  check(there);
}

TEST_CASE("A promise keeps its direction across devices", "[sync][identities][milestones]") {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1).identity_id;
  const auto bob = laptop.people.create(id, 2).identity_id;
  contract::NewCard note;
  note.title = "Meeting";
  const auto card = contract::create_card(here, id, note).card_id;
  using Role = contract::MilestonePersonRole;
  contract::NewMilestone promise;
  promise.people =
      std::vector<contract::MilestonePerson>{{alice, Role::Responsible}, {bob, Role::PromisedTo}};
  const auto made = contract::add_card_milestone(here, id, card, promise);
  devices.share();
  using Outcome = contract::MilestoneResolutionOutcome;
  const auto check = [&](holder_context& context, Outcome expected) {
    const auto saved = contract::list_card_milestones(context, id, card);
    REQUIRE(saved.size() == 1);
    CHECK(saved[0].milestone_id == made.milestone_id);
    CHECK(saved[0].resolution.outcome == expected);
    REQUIRE(saved[0].people.size() == 2);
    CHECK(saved[0].people[0].identity_id == alice);
    CHECK(saved[0].people[0].role == Role::Responsible);
    CHECK(saved[0].people[1].identity_id == bob);
    CHECK(saved[0].people[1].role == Role::PromisedTo);
    using Filter = contract::ListIdentityMilestonesOutcome;
    const auto open = [&](const auto& subject, const auto& recipient) {
      return contract::list_identity_milestones(
          context,
          id,
          subject,
          contract::ListIdentityMilestonesRole::Responsible,
          recipient,
          Filter::Outstanding,
          {},
          {},
          {},
          {},
          {},
          {},
          1,
          {}
      );
    };
    CHECK(open(bob, alice).items.empty());
    const auto page = open(alice, bob);
    const auto briefing = contract::get_identity_briefing(
        context,
        id,
        bob,
        "2026-05-01T00:00:00Z",
        "2026-06-01T00:00:00Z",
        "2026-07-01T00:00:00Z",
        alice,
        5
    );
    CHECK(briefing.responsible.empty());
    REQUIRE(briefing.promised_to.size() == page.items.size());
    if (expected == Outcome::Outstanding) {
      REQUIRE(page.items.size() == 1);
      CHECK(page.items[0].milestone_id == made.milestone_id);
      CHECK(briefing.promised_to[0].milestone_id == made.milestone_id);
      CHECK(page.items[0].card_id == card);
    } else {
      CHECK(page.items.empty());
    }
    return saved[0].dates.size();
  };
  CHECK(check(there, Outcome::Outstanding) == 0);
  contract::MilestoneUpdate move;
  move.resolution = contract::MilestoneResolution{Outcome::Completed};
  move.dates = std::vector<contract::MilestoneDate>{{"due", "2026-12-15", {}}};
  contract::update_card_milestone(there, id, card, made.milestone_id, move);
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  CHECK(check(here, Outcome::Completed) == 1);
  contract::MilestoneUpdate reopen;
  reopen.resolution = contract::MilestoneResolution{Outcome::Outstanding};
  contract::update_card_milestone(here, id, card, made.milestone_id, reopen);
  devices.converge();
  CHECK(check(there, Outcome::Outstanding) == 1);
}

TEST_CASE(
    "A device that knows less about a milestone still syncs it, and loses nothing",
    "[sync][identities][milestones]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  contract::NewCard note;
  note.title = "Meeting";
  const auto card = contract::create_card(here, id, note).card_id;
  const auto made = contract::add_card_milestone(here, id, card, {});
  devices.share();

  // The laptop has a newer Holder.
  const auto path = holder::core::card_rel_path(card);
  const auto read = [&](Device& device) {
    const auto bytes = device.blob(path);
    const auto& key = device.project.project_key_id;
    return key ? privacy::decrypt_project_blob(id, *key, bytes) : bytes;
  };
  auto text = read(laptop);
  const auto line = "milestone_id: " + made.milestone_id + "\n";
  REQUIRE(text.find(line) != std::string::npos);
  text.insert(
      text.find(line) + line.size(),
      "    outcome: delegated\n    people: [{identity_id: " + uuid_v4() + ", role: helper}]\n"
  );
  laptop.replace(path, text);
  laptop.push();

  // The phone changed the same card meanwhile, and changes the milestone afterwards.
  contract::CardUpdate words;
  words.title = "Meeting with Bob";
  words.base_revision = contract::get_card(there, id, card).revision;
  contract::update_card(there, id, card, words);
  auto merged = phone.pull();
  CHECK(merged.merged_card_ids == std::vector{card});
  merged.merged_card_ids.clear();
  CHECK(merged.empty());
  const auto shown = contract::list_card_milestones(there, id, card);
  REQUIRE(shown.size() == 1);
  CHECK(shown[0].resolution.outcome == contract::MilestoneResolutionOutcome::Outstanding);
  contract::MilestoneUpdate describe;
  describe.description = "Send the draft";
  contract::update_card_milestone(there, id, card, made.milestone_id, describe);
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(read(*device).find("Meeting with Bob") != std::string::npos);
    CHECK(read(*device).find("Send the draft") != std::string::npos);
    CHECK(read(*device).find("outcome: delegated") != std::string::npos);
    CHECK(read(*device).find("role: helper") != std::string::npos);
  }
}

TEST_CASE(
    "Card roles follow a person across devices and name changes",
    "[sync][identities][links]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  holder_context there(phone.db, phone.fts, &phone.git);
  const auto& id = laptop.project.project_id;
  auto alice = laptop.people.create(id, 1);
  const auto bob = laptop.people.create(id, 2);
  const auto old = laptop.record(alice, "known_as", "Alice Jones");
  alice = laptop.people.set_preferred_name(id, alice.identity_id, {}, old.claim_id);
  contract::NewCard letter;
  letter.title = "Catalogue";
  letter.content = "Alice Jones wrote about the manuscripts.";
  const auto card = contract::create_card(here, id, letter).card_id;
  const auto link = [&](const Identity& person, const std::string& role) {
    contract::NewLink request;
    request.target_type = contract::NewLinkTargetType::Identity;
    request.target_id = person.identity_id;
    request.kind = role;
    contract::add_card_link(here, id, card, request);
  };
  link(alice, "about");
  link(bob, "authored_by");
  devices.share();
  const auto read = [&](holder_context& context, const Identity& person) {
    return contract::list_identity_backlinks(context, id, person.identity_id, false);
  };
  const auto before = read(there, bob);
  REQUIRE(before.size() == 1);
  CHECK(before.front().kind == "authored_by");

  // The phone learns a new name while the laptop corrects the author.
  const auto next = phone.record(alice, "known_as", "Alice Smith");
  phone.select(alice, next);
  link(alice, "authored_by");
  contract::remove_card_link(
      here,
      id,
      card,
      contract::RemoveCardLinkTargetType::Identity,
      bob.identity_id,
      "authored_by",
      {}
  );
  link(bob, "mentions");
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* context : {&here, &there}) {
    const auto roles = read(*context, alice);
    REQUIRE(roles.size() == 2);
    CHECK(roles[0].source_id == card);
    CHECK(roles[1].source_id == card);
    CHECK(roles[0].kind != roles[1].kind);
    for (const auto& role : roles)
      CHECK((role.kind == "about" || role.kind == "authored_by"));
    const auto mentions = read(*context, bob);
    REQUIRE(mentions.size() == 1);
    CHECK(mentions.front().kind == "mentions");
    CHECK(
        contract::get_identity(*context, id, alice.identity_id).preferred_name_claim_id ==
        next.claim_id
    );
    CHECK(contract::get_card(*context, id, card).content == letter.content);
    const auto surname = contract::search_identities(*context, id, "Smi", 20, {});
    REQUIRE(surname.items.size() == 1);
    CHECK(surname.items.front().identity_id == alice.identity_id);
    REQUIRE(surname.items.front().matched_name);
    CHECK(surname.items.front().matched_name->claim_id == next.claim_id);
    const auto hits = contract::search_identities(*context, id, "manuscripts", 20, {});
    REQUIRE(hits.items.size() == 2);
    for (const auto& hit : hits.items) {
      REQUIRE(hit.cards.size() == 1);
      CHECK(hit.cards.front().card_id == card);
      if (hit.identity_id == alice.identity_id) {
        CHECK(hit.preferred_name == "Alice Smith");
        CHECK(hit.cards.front().roles == std::vector<std::string>{"about", "authored_by"});
      } else {
        CHECK(hit.identity_id == bob.identity_id);
        CHECK_FALSE(hit.preferred_name);
        CHECK(hit.cards.front().roles == std::vector<std::string>{"mentions"});
      }
    }
  }
}

TEST_CASE("An unavailable person leaves a removable local link", "[sync][identities][links]") {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  holder_context here(laptop.db, laptop.fts, &laptop.git);
  const auto& id = laptop.project.project_id;
  const auto person = laptop.people.create(id, 1);
  contract::NewCard note;
  note.title = "Meeting";
  const auto card = contract::create_card(here, id, note).card_id;
  contract::NewLink link;
  link.target_type = contract::NewLinkTargetType::Identity;
  link.target_id = person.identity_id;
  contract::add_card_link(here, id, card, link);
  devices.share();

  // Another Git writer removes the file. The reference must stay inspectable.
  const auto path = identity_rel_path(person.identity_id);
  fs::remove(fs::path(phone.project.root_path) / path);
  phone.git.remove_path(path);
  phone.git.commit("Remove the person outside Holder");
  phone.push();
  REQUIRE(laptop.pull().empty());
  const auto links = contract::list_card_links(here, id, card, false);
  REQUIRE(links.size() == 1);
  CHECK(links.front().target_id == person.identity_id);
  CHECK(contract::search_identities(here, id, "Meeting", 20, {}).items.empty());
  REQUIRE_THROWS_AS(
      contract::list_identity_backlinks(here, id, person.identity_id, true),
      contract::NotFound
  );
  REQUIRE_THROWS_AS(contract::add_card_link(here, id, card, link), contract::NotFound);
  CHECK(contract::remove_card_link(
            here,
            id,
            card,
            contract::RemoveCardLinkTargetType::Identity,
            person.identity_id,
            "ref",
            {}
  )
            .empty());
  devices.converge();
  CHECK(card::LinkRepo(phone.db).list_outgoing(id, card).empty());
}

TEST_CASE("A preferred name clash leaves both choices available", "[sync][identities]") {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  auto alice = laptop.people.create(id, 1);
  const bool clear = GENERATE(false, true);
  if (clear) {
    const auto original = laptop.record(alice, "known_as", "Alice");
    alice = laptop.people.set_preferred_name(id, alice.identity_id, {}, original.claim_id);
  }
  devices.share();
  const auto ours = laptop.record(alice, "known_as", "Alice Jones");
  const auto theirs = phone.record(alice, "known_as", "Alice Smith");
  const auto local_choice = clear ? std::nullopt : std::optional(ours.claim_id);
  laptop.people
      .set_preferred_name(id, alice.identity_id, alice.preferred_name_claim_id, local_choice);
  phone.select(alice, theirs);
  phone.push();
  const auto changes = laptop.pull();
  REQUIRE(changes.clashes.size() == 1);
  const auto& clash = changes.clashes.front();
  CHECK(clash.path == identity_rel_path(alice.identity_id));
  CHECK(clash.field == "preferred_name_claim_id");
  CHECK_FALSE(clash.kept_this_device);
  CHECK_FALSE(clash.label);
  CHECK(clash.dropped_text == local_choice);
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    const auto selected = device->people.get(id, alice.identity_id);
    REQUIRE(selected);
    CHECK(selected->preferred_name_claim_id == theirs.claim_id);
    CHECK(device->people.find_by_name(id, "Alice Jones") == std::vector<Identity>{*selected});
    CHECK(device->people.find_by_name(id, "Alice Smith") == std::vector<Identity>{*selected});
  }
  // The later, uneventful pull leaves the notice available for a user to act on.
  const auto state = project::ProjectSyncRepo(laptop.db).get(id);
  REQUIRE(state);
  REQUIRE(state->last_pull_changes);
  const auto& notices = state->last_pull_changes->changes.clashes;
  REQUIRE(notices.size() == 1);
  const auto restored = laptop.people.set_preferred_name(
      id,
      alice.identity_id,
      theirs.claim_id,
      notices.front().dropped_text
  );
  REQUIRE(restored.preferred_name_claim_id == local_choice);
  devices.converge();
  CHECK(phone.people.get(id, alice.identity_id) == restored);
}

TEST_CASE("Reformatting a person cannot undo a choice of name", "[sync][identities]") {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  const auto name = laptop.record(alice, "known_as", "Alice");
  devices.share();
  const auto path = identity_rel_path(alice.identity_id);
  const auto compact = nlohmann::json::parse(render_identity(alice)).dump();
  SECTION("local edit") {
    laptop.select(alice, name);
    phone.replace(path, compact);
  }
  SECTION("remote edit") {
    phone.select(alice, name);
    laptop.replace(path, compact);
  }
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    const auto selected = device->people.get(id, alice.identity_id);
    REQUIRE(selected);
    CHECK(selected->preferred_name_claim_id == name.claim_id);
  }
}

TEST_CASE(
    "An independent import of the same assertion cannot undo withdrawal",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  devices.share();
  const auto imported = laptop.record(alice, "known_as", "Alicia");
  phone.people.save(id, {}, {imported});
  auto& withdrawing = GENERATE(false, true) ? laptop : phone;
  const auto withdrawn = withdrawing.people.withdraw(id, imported.claim_id);
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(device->people.get_claim(id, imported.claim_id) == withdrawn);
    CHECK(device->people.find_by_name(id, "Alicia").empty());
  }
}

TEST_CASE(
    "A withdrawal survives a concurrent correction or repeat withdrawal",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  const auto original = laptop.record(alice, "known_as", "Alcie");
  devices.share();
  const auto withdrawn = laptop.people.withdraw(id, original.claim_id);
  std::optional<Claim> correction;
  SECTION("both withdraw") { CHECK(phone.people.withdraw(id, original.claim_id) == withdrawn); }
  SECTION("the other device corrects the mistake") {
    correction = phone.record(alice, "known_as", "Alice", {}, original.claim_id);
  }
  SECTION("the other device rewrites only the JSON formatting") {
    phone.replace(
        claim_rel_path(original.claim_id),
        nlohmann::json::parse(render_claim(original)).dump()
    );
  }
  phone.push();
  CHECK(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(device->people.get_claim(id, original.claim_id) == withdrawn);
    CHECK(device->people.find_by_name(id, "Alcie").empty());
    CHECK(device->people.claims_about(id, original.subject).size() == (correction ? 2 : 1));
    if (correction) {
      CHECK(device->people.get_claim(id, correction->claim_id) == correction);
      CHECK(device->people.find_by_name(id, "Alice") == std::vector<Identity>{alice});
    }
  }
}

TEST_CASE(
    "Concurrent edits to an assertion cannot splice two accounts together",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  const auto original = laptop.record(alice, "met_in", "Bristol");
  devices.share();
  // Holder's own corrections use new IDs. Another writer could change the original file.
  auto left = original;
  left.value = ClaimText{"Birmingham"};
  auto right = original;
  right.asserted_by = alice.identity_id;
  const auto path = claim_rel_path(original.claim_id);
  laptop.replace(path, render_claim(left));
  const auto local_commit = laptop.head();
  const auto local_bytes = laptop.blob(path);
  phone.replace(path, render_claim(right));
  phone.push();
  const auto changes = laptop.pull();
  REQUIRE(changes.clashes.size() == 1);
  const auto& clash = changes.clashes.front();
  CHECK(clash.path == path);
  CHECK_FALSE(clash.kept_this_device);
  CHECK_FALSE(clash.field);
  CHECK_FALSE(clash.label);
  CHECK_FALSE(clash.dropped_text);
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(device->people.get_claim(id, original.claim_id) == right);
    CHECK(device->git.read_blob_at(local_commit, path) == local_bytes);
  }
}

TEST_CASE(
    "A failed pull preserves local evidence and a card edit through repair",
    "[sync][identities]"
) {
  TwoDevices devices(GENERATE(false, true));
  auto& laptop = devices.laptop;
  auto& phone = devices.phone;
  const auto& id = laptop.project.project_id;
  const auto alice = laptop.people.create(id, 1);
  Card card;
  card.project_id = id;
  card.card_id = uuid_v4();
  card.title = "Service";
  card.created_at = card.updated_at = 1;
  laptop.cards.create(card, "Check dates");
  devices.share();
  const auto local = laptop.record(alice, "known_as", "Alice");
  const auto local_path = claim_rel_path(local.claim_id);
  const auto local_bytes = laptop.blob(local_path);
  laptop.cards.update_content(card.card_id, "Book boiler service", std::nullopt, 3);
  const auto incoming = phone.record(alice, "occupation", "Bookbinder");
  const auto path = claim_rel_path(incoming.claim_id);
  phone.replace(path, "{");
  phone.push();
  const auto failed = laptop.run(true, true);
  REQUIRE(failed.pull.status == sync::PullPhaseStatus::Failed);
  CHECK_FALSE(failed.push.attempted);
  CHECK(laptop.blob(local_path) == local_bytes);
  CHECK(laptop.blob(path) == phone.blob(path));
  CHECK(laptop.people.get_claim(id, local.claim_id) == local);
  CHECK_FALSE(laptop.people.get_claim(id, incoming.claim_id));
  const auto check_card = [&](Device& device) {
    const auto current = device.cards.get(card.card_id);
    REQUIRE(current);
    CHECK(device.cards.get_content(*current) == "Book boiler service");
  };
  check_card(laptop);

  phone.replace(path, render_claim(incoming));
  phone.push();
  REQUIRE(laptop.pull().empty());
  devices.converge();
  for (auto* device : {&laptop, &phone}) {
    CHECK(device->people.get_claim(id, local.claim_id) == local);
    CHECK(device->people.get_claim(id, incoming.claim_id) == incoming);
    CHECK(device->people.claims_about(id, local.subject).size() == 2);
    check_card(*device);
  }
}
} // namespace
