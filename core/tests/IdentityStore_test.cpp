#include "core_test_helpers.h"

#if __has_include(<catch2/generators/catch_generators.hpp>)
#include <catch2/generators/catch_generators.hpp>
#endif

#include "capi/Context.h"
#include "card/CardMutation.h"
#include "card/CardRepo.h"
#include "identity/IdentityManifest.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "model/ConflictError.h"
#include "platform/DatabaseRebuild.h"
#include "platform/Migrations.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectStore.h"
#include "project/Rebuilder.h"
#include "project/StartupRecovery.h"
#include <holder/holder_api.h>

#include <git2.h>
#include <nlohmann/json.hpp>
#include <sqlite3.h>

#include <algorithm>
#include <limits>

namespace {
using namespace holder;
using namespace holder::identity;
using namespace holder::model;
namespace fs = std::filesystem;

struct People {
  fs::path dir = test::make_temp_dir();
  test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  platform::Db db = test::open_db_with_schema(dir / "holder.db");
  IdentityStore records{db};
  core::RealFs files;
  Project make_project(const std::string& mode) {
    Project project;
    project.name = "Research";
    project.privacy_mode = mode;
    return project::ProjectStore(db).create(project, uuid_v4, dir / "projects");
  }

  Project project;
  fs::path root;
  std::string id;
  Identity alice;
  Claim name;

  explicit People(const std::string& mode = "plain")
      : project(make_project(mode)),
        root(project.root_path),
        id(project.project_id),
        alice{id, generate_id(project.id_scheme), 100, uuid_v4()} {
    name.project_id = id;
    name.claim_id = *alice.preferred_name_claim_id;
    name.subject = {"identity", alice.identity_id};
    name.property = "known_as";
    name.value = ClaimText{"Amélie Strauss"};
    name.recorded_at = 102;
    name.validity = ClaimFrom{-4000000000LL, 600};
  }

  std::string head() const {
    git::GitRepo repo;
    repo.open_existing(root);
    return repo.head_oid().value();
  }

  void rebuild() { store::Rebuilder(db, nullptr).rebuild_project(project); }
};

TEST_CASE(
    "Upgrading a v26 index finds existing Git author claims without rewriting them",
    "[identities]"
) {
  People f;
  f.records.save(f.id, {f.alice}, {f.name});
  f.db.exec("DROP INDEX idx_claims_git_author; DROP INDEX idx_claims_git_listing;"
            "UPDATE schema_version SET version = 26;");
  // A previous reader could already have indexed the project's text claims.
  Claim claim;
  claim.project_id = f.id;
  claim.subject = {"identity", f.alice.identity_id};
  claim.property = "git_author";
  claim.value = ClaimText{"Amélie <work@example.org>"};
  const auto saved = f.records.add_claim(claim);
  const auto head = f.head();
  REQUIRE(platform::Migrations::migrate_to_latest(f.db));
  CHECK_FALSE(platform::Migrations::migrate_to_latest(f.db));
  const auto match = f.records.resolve_git_author(f.id, "Amélie", "work@example.org", 42);
  CHECK(match.identity_id == f.alice.identity_id);
  CHECK(match.claim_ids == std::vector<std::string>{saved.claim_id});
  CHECK(f.records.git_author_claims(f.id, {}, "", 10) == std::vector<Claim>{saved});
  CHECK(f.head() == head);
}

TEST_CASE(
    "A checkout reconstructs identities, aliases, evidence and competing claims",
    "[identities]"
) {
  for (const std::string mode : {"plain", "encrypted_git"}) {
    CAPTURE(mode);
    People f(mode);
    auto& records = f.records;
    const auto& id = f.id;
    f.rebuild();
    CHECK(records.find_by_name(id, "Amélie Strauss").empty());
    CHECK_FALSE(fs::exists(f.root / "identities"));

    Identity scholar{id, uuid_v4(), 50, std::nullopt};
    records.save(id, {scholar, f.alice}, {f.name});
    CHECK(records.get(id, scholar.identity_id) == scholar);
    Claim alias = f.name;
    alias.claim_id = uuid_v7();
    alias.value = ClaimText{"A. Smith"};
    alias.validity = ClaimUntil{12};
    f.alice.preferred_name_claim_id = alias.claim_id;
    records.save(id, {f.alice}, {alias});
    CHECK(records.find_by_name(id, "AME\xCC\x81LIE STRAUSS") == std::vector<Identity>{f.alice});

    Claim first;
    first.project_id = id;
    first.claim_id = uuid_v7();
    first.subject = {"card", "manuscript"};
    first.property = "attributed_to";
    first.value = ClaimRelationship{f.name.subject};
    first.asserted_by = scholar.identity_id;
    first.source = ClaimReference{"resource", "first-edition"};
    first.recorded_at = 500;
    Claim second = first;
    second.claim_id = uuid_v4();
    second.source = ClaimReference{"resource", "second-edition"};
    Claim account = f.name;
    account.claim_id = uuid_v4();
    account.property = "account";
    account.value = ClaimAccount{"gitlab", "example.org", "login", "alice@example.org"};
    account.validity = ClaimFrom{1, std::nullopt};
    records.save(id, {}, {first, second, account});

    Claim correction = alias;
    correction.claim_id = uuid_v4();
    correction.value = ClaimText{"A. Smyth"};
    correction.corrects = alias.claim_id;
    correction.source = ClaimReference{"claim", first.claim_id};
    alias.withdrawn = true;
    f.alice.preferred_name_claim_id = correction.claim_id;
    records.save(id, {f.alice}, {alias, correction});

    const auto verify = [&](IdentityStore& index) {
      CHECK(index.get(id, f.alice.identity_id) == f.alice);
      CHECK(index.get(id, scholar.identity_id) == scholar);
      CHECK(index.find_by_name(id, "AMÉLIE STRAUSS") == std::vector<Identity>{f.alice});
      CHECK(index.find_by_name(id, "a. smyth") == std::vector<Identity>{f.alice});
      CHECK(index.find_by_name(id, "a. smith").empty());
      for (const auto& expected : {f.name, alias, correction, first, second, account})
        CHECK(index.get_claim(id, expected.claim_id) == expected);
      const auto links = index.claims_about(id, first.subject);
      REQUIRE(links.size() == 2);
      CHECK(links == index.claims_to(id, f.name.subject));
      CHECK(links[0].claim_id != links[1].claim_id);
      CHECK(index.claims_to(id, {"card", f.alice.identity_id}).empty());
    };
    verify(records);
    REQUIRE(platform::audit_core_durable_ownership(f.db, f.dir / "quarantine.json") == 0);

    git::GitRepo history;
    history.open_existing(f.root);
    const auto commits =
        history.history_for_paths({"identities", "claims"}, 20, std::nullopt).commits;
    REQUIRE(commits.size() == 4);
    for (const auto& commit : commits) {
      CHECK(commit.message == "Update identities and claims");
      for (const auto& path : commit.changed_paths) {
        REQUIRE(is_identity_record_path(path));
        const auto blob = history.read_blob_at(commit.oid, path);
        REQUIRE(blob);
        if (mode == "encrypted_git") {
          CHECK(blob->starts_with("HolderPriv1"));
          CHECK(blob->find("Strauss") == std::string::npos);
          CHECK(blob->find("alice@example.org") == std::string::npos);
        } else {
          CHECK(nlohmann::json::parse(*blob).at("version") == 1);
        }
      }
    }
    const auto clone = f.dir / "checkout";
    git_repository* raw = nullptr;
    REQUIRE(git_clone(&raw, f.root.string().c_str(), clone.string().c_str(), nullptr) == 0);
    git_repository_free(raw);
    auto fresh = test::open_db_with_schema(f.dir / "fresh.db");
    const auto projects = project::recover_project_roots(fresh, nullptr, {clone}, uuid_v4, true);
    REQUIRE(projects.size() == 1);
    IdentityStore rebuilt(fresh);
    verify(rebuilt);
  }
}

TEST_CASE(
    "The v20 migration and name and relationship indices are project scoped",
    "[identities]"
) {
  People f;
  f.db.exec("DROP TABLE claim_name_words; DROP TABLE claims; DROP TABLE identities; "
            "UPDATE schema_version SET version=20;");
  REQUIRE(platform::Migrations::migrate_to_latest(f.db));
  CHECK_FALSE(platform::Migrations::migrate_to_latest(f.db));
  f.rebuild();
  f.records.save(f.id, {f.alice}, {f.name});
  auto other = f.make_project("plain");
  auto person = f.alice;
  auto name = f.name;
  person.project_id = name.project_id = other.project_id;
  person.created_at = 42;
  name.recorded_at = 43;
  auto link = name;
  link.claim_id = uuid_v4();
  link.property = "worked_with";
  link.value = ClaimRelationship{{"identity", person.identity_id}};
  f.records.save(other.project_id, {person}, {name, link});
  f.rebuild();
  CHECK(f.records.find_by_name(f.id, "Amélie Strauss") == std::vector<Identity>{f.alice});
  CHECK(
      f.records.find_by_name(other.project_id, "Amélie Strauss") == std::vector<Identity>{person}
  );
  CHECK(f.records.get_claim(f.id, name.claim_id) == f.name);
  CHECK(f.records.get_claim(other.project_id, name.claim_id) == name);
  CHECK_FALSE(f.records.get_claim(f.id, link.claim_id));
  CHECK(f.records.claims_to(f.id, name.subject).empty());
  CHECK(f.records.claims_to(other.project_id, name.subject) == std::vector<Claim>{link});
  CHECK(f.records.claims_about(f.id, name.subject) == std::vector<Claim>{f.name});
  CHECK_THROWS(f.records.save(f.id, {person}, {}));
  CHECK_THROWS(f.records.save(f.id, {}, {name}));
  project::ProjectRepo(f.db).remove(other.project_id);
  CHECK(f.records.get(f.id, person.identity_id) == f.alice);
  REQUIRE(f.records.search(f.id, "Str", {}, 10).size() == 1);
}

TEST_CASE(
    "Upgrading v21, v22 or v23 adds spelling variant lookup without changing the project",
    "[identities][rebuild]"
) {
  People f("encrypted_git");
  auto former = f.name;
  former.claim_id = uuid_v4();
  former.value = ClaimText{"Amélie Jones"};
  f.records.save(f.id, {f.alice}, {f.name, former});
  f.records.withdraw(f.id, former.claim_id);
  const auto head = f.head();
  const int version = GENERATE(21, 22, 23);
  CAPTURE(version);
  f.db.exec(
      "DROP TABLE claim_name_words; UPDATE schema_version SET version=" + std::to_string(version) +
      ";"
  );
  if (version < 23) {
    f.db.exec("ALTER TABLE cards DROP COLUMN card_type;"
              "ALTER TABLE card_text_revisions DROP COLUMN body_start;");
  }
  if (version >= 22) {
    f.db.exec("CREATE TABLE claim_name_words(project_id TEXT NOT NULL, claim_id TEXT NOT NULL, "
              "start_byte INTEGER NOT NULL, word_key TEXT NOT NULL, "
              "PRIMARY KEY(project_id,claim_id,start_byte), "
              "FOREIGN KEY(project_id,claim_id) REFERENCES claims(project_id,claim_id) "
              "ON DELETE CASCADE) WITHOUT ROWID;"
              "CREATE INDEX idx_claim_name_words_prefix ON claim_name_words(project_id,word_key);"
              "INSERT INTO claim_name_words SELECT project_id,claim_id,8,'strauss' FROM claims "
              "WHERE name_key IS NOT NULL;");
  }

  SECTION("An in-place upgrade needs only the folded names already in the database") {
    index::FtsIndexer index(f.db);
    if (version == 23) {
      f.db.exec(
          "INSERT INTO cards(card_id,project_id,title,rel_path,created_at,updated_at,card_type) "
          "SELECT 'reply',project_id,'Reply','reply.md',1,1,'ai' FROM projects;"
      );
      index.upsert_card(
          "reply",
          f.id,
          "Reply",
          "The catalogue",
          {},
          contract::CardPrompt{"Which book?", {}, {}, {}, {}}
      );
    }
    test::EnvGuard locked{"HOLDER_TEST_KEYSTORE_DIR", (f.dir / "empty").string()};
    REQUIRE(platform::Migrations::migrate_to_latest(f.db));
    CHECK_FALSE(platform::Migrations::migrate_to_latest(f.db));
    if (version == 23) {
      const auto reply = card::CardRepo(f.db).get("reply");
      REQUIRE(reply);
      CHECK(reply->card_type == "ai");
      CHECK(index.get_body("reply") == "The catalogue");
    }
    CHECK_THROWS_AS(f.records.search(f.id, "Amelie", {}, 10), privacy::PrivacyError);
  }
  SECTION("Offline rebuild can preview an unindexed checkout before replacing it") {
    f.db.exec("DELETE FROM claims; DELETE FROM identities;");
    f.db.close();
    platform::DatabaseRebuildRequest request;
    request.database_path = f.dir / "holder.db";
    request.backup_root = f.dir / "backups";
    request.schema_sql = f.files.read_file(SCHEMA_SQL_PATH);
    request.project_roots = {f.root};
    REQUIRE_NOTHROW(platform::rebuild_database_projection(request));
    f.db.open(request.database_path);
  }
  CHECK(
      platform::Migrations::read_schema_version(f.db) == platform::Migrations::latest_schema_version
  );
  const auto hits = f.records.search(f.id, "STRAUSS", {}, 10);
  REQUIRE(hits.size() == 1);
  CHECK(hits.front().matched_name == f.name);
  const auto variants = f.records.search(f.id, "Amelie Str", {}, 10);
  REQUIRE(variants.size() == 1);
  CHECK(variants.front().matched_name == f.name);
  CHECK(variants.front().preferred_name == "Amélie Strauss");
  CHECK(f.records.find_by_name(f.id, "Amelie Strauss").empty());
  CHECK(f.records.search(f.id, "Jones", {}, 10).empty());
  CHECK(f.head() == head);
}

TEST_CASE(
    "A phrase linked to a missing person cannot hide another person's card",
    "[identities][search]"
) {
  People f;
  f.records.save(f.id, {f.alice}, {f.name});
  Identity missing{f.id, uuid_v4(), 100, std::nullopt};
  index::FtsIndexer fts(f.db);
  // Model a restored link whose target is not in this checkout yet.
  const auto note = [&](const std::string& card, const Identity& person, const std::string& body) {
    f.db.exec(
        "INSERT INTO cards(card_id,project_id,title,rel_path,created_at,updated_at) VALUES('" +
        card + "','" + f.id + "','Note','" + card +
        ".md',1,1);"
        "INSERT INTO card_links(project_id,from_card_id,to_card_id,to_type,kind,created_at) "
        "VALUES('" +
        f.id + "','" + card + "','" + person.identity_id + "','identity','about',1);"
    );
    fts.upsert_card(card, f.id, "Note", body, {});
  };
  note("direct", missing, "Tea or coffee");
  note("reverse", f.alice, "Coffee or tea");
  const auto search = [&] {
    return f.records.search(f.id, "tea \"OR\" coffee", {}, 10);
  };
  const auto before = search();
  REQUIRE(before.size() == 1);
  REQUIRE(before.front().cards.size() == 1);
  CHECK(before.front().position.identity_id == f.alice.identity_id);
  CHECK_FALSE(before.front().cards.front().phrase_match);
  CHECK(before.front().cards.front().excerpt == "[Coffee] [or] [tea]");

  f.records.save(f.id, {missing}, {});
  const auto after = search();
  REQUIRE(after.size() == 1);
  REQUIRE(after.front().cards.size() == 1);
  CHECK(after.front().position.identity_id == missing.identity_id);
  CHECK(after.front().cards.front().phrase_match);
  CHECK(after.front().cards.front().excerpt == "[Tea or coffee]");
}

TEST_CASE(
    "A locked project cannot leak names from the local projection or replace records",
    "[identities]"
) {
  People f("encrypted_git");
  f.records.save(f.id, {f.alice}, {f.name});
  const auto path = claim_rel_path(f.name.claim_id);
  const auto before = f.files.read_file(f.root / path);
  const auto head = f.head();
  const auto check = privacy::run_encryption_safety_check(f.project.root_path);
  REQUIRE(check.ok);
  CHECK(check.checked_files == 2);

  SECTION("Key material is unavailable") {
    test::EnvGuard locked{"HOLDER_TEST_KEYSTORE_DIR", (f.dir / "empty").string()};
    CHECK_THROWS_AS(f.records.get(f.id, f.alice.identity_id), privacy::PrivacyError);
    CHECK_THROWS_AS(f.records.get_claim(f.id, f.name.claim_id), privacy::PrivacyError);
    CHECK_THROWS_AS(f.records.find_by_name(f.id, "Amélie Strauss"), privacy::PrivacyError);
    CHECK_THROWS_AS(f.records.save(f.id, {f.alice}, {}), privacy::PrivacyError);
    CHECK_THROWS_AS(f.rebuild(), privacy::PrivacyError);
    CHECK(f.files.read_file(f.root / path) == before);
  }
  SECTION("The keyring contains a different project's key") {
    const auto other = f.make_project("encrypted_git");
    const auto key = f.dir / "keys" / (*f.project.project_key_id + ".key");
    const auto right = f.files.read_file(key);
    f.files.write_file(key, f.files.read_file(f.dir / "keys" / (*other.project_key_id + ".key")));
    CHECK_THROWS_AS(f.records.get(f.id, f.alice.identity_id), privacy::PrivacyError);
    CHECK_THROWS_AS(f.records.save(f.id, {f.alice}, {}), privacy::PrivacyError);
    f.files.write_file(key, right);
  }
  SECTION("Plaintext is refused in the working tree and Git index") {
    git::RealGitOps repo;
    repo.open_or_init(f.root);
    repo.write_file(path, render_claim(f.name));
    repo.stage_path(path);
    CHECK_THROWS_AS(
        privacy::assert_encryption_push_safe(f.project.root_path),
        privacy::PrivacyError
    );
    CHECK_THROWS_AS(
        privacy::assert_encryption_index_paths_safe(f.project.root_path, {path}),
        privacy::PrivacyError
    );
    CHECK_THROWS(f.rebuild());
  }
  CHECK(f.head() == head);
  CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
}

TEST_CASE("Invalid identity changes leave the index, files and history intact", "[identities]") {
  People f;
  f.records.save(f.id, {f.alice}, {f.name});
  const auto head = f.head();
  const auto path = f.root / claim_rel_path(f.name.claim_id);
  const auto original = f.files.read_file(path);
  auto other = f.name;
  other.claim_id = uuid_v4();

  SECTION("A batch cannot add a blank alias") {
    other.value = ClaimText{" \t\u00a0\u2003"};
    CHECK_THROWS_AS(f.records.save(f.id, {}, {other}), std::invalid_argument);
  }
  SECTION("A correction has its own ID") {
    auto changed = f.name;
    changed.value = ClaimText{"Another name"};
    CHECK_THROWS_AS(f.records.save(f.id, {}, {changed}), ConflictError);
    other.corrects = uuid_v4();
    CHECK_THROWS(f.records.save(f.id, {}, {other}));
    CHECK_THROWS(f.records.save(f.id, {}, {f.name, f.name}));
  }
  SECTION("A preferred name must belong to the person and be live") {
    auto changed = f.alice;
    changed.preferred_name_claim_id = other.claim_id;
    CHECK_THROWS(f.records.save(f.id, {changed}, {}));
    other.subject.object_id = uuid_v4();
    CHECK_THROWS(f.records.save(f.id, {changed}, {other}));
    other.subject = f.name.subject;
    other.withdrawn = true;
    CHECK_THROWS(f.records.save(f.id, {changed}, {other}));
    other.withdrawn = false;
    other.property = "email";
    CHECK_THROWS(f.records.save(f.id, {changed}, {other}));
    changed.created_at = 12345;
    CHECK_THROWS_AS(f.records.save(f.id, {changed}, {}), ConflictError);
  }
  SECTION("An identical save is a no-op") { f.records.save(f.id, {f.alice}, {f.name}); }
  CHECK_FALSE(f.records.get_claim(f.id, other.claim_id));
  CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
  CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
  CHECK(f.files.read_file(path) == original);
  CHECK(f.head() == head);
}

TEST_CASE(
    "Identity discovery ignores unrelated files but still checks record paths",
    "[identities]"
) {
  People f;
  fs::create_directories(f.root / "identities");
  fs::create_directories(f.root / "claims");
  f.files.write_file(f.root / "identities/.DS_Store", "metadata");
  f.files.write_file(f.root / "identities/._a.json", "metadata");
  f.files.write_file(f.root / "claims/notes.txt", "notes");
  CHECK_FALSE(needs_identity_index(f.db, f.project));
  CHECK(f.records.find_by_name(f.id, "Amélie Strauss").empty());
  REQUIRE_NOTHROW(f.rebuild());

  SECTION("A JSON file outside the expected shard is still an error") {
    f.files.write_file(f.root / "claims/misplaced.json", render_claim(f.name));
    CHECK(needs_identity_index(f.db, f.project));
  }
  SECTION("A symlink is refused even without a JSON extension") {
    std::error_code error;
    fs::create_symlink(f.root / "claims/notes.txt", f.root / "identities/link", error);
    if (error) return; // Windows without symlink privileges.
  }
  CHECK_THROWS(f.records.get(f.id, f.alice.identity_id));
  CHECK_THROWS(f.rebuild());
}

TEST_CASE("Damaged or misplaced records cannot be silently replaced", "[identities]") {
  People f;
  f.records.save(f.id, {f.alice}, {f.name});
  const auto head = f.head();
  const auto path = f.root / claim_rel_path(f.name.claim_id);
  auto body = nlohmann::json::parse(f.files.read_file(path));
  auto withdrawn = f.name;
  withdrawn.withdrawn = true;
  SECTION("The file has been lost") {
    fs::remove(path);
    CHECK_THROWS(platform::audit_core_durable_ownership(f.db, f.dir / "quarantine.json"));
    CHECK_THROWS_AS(f.records.save(f.id, {}, {withdrawn}), ConflictError);
    CHECK_FALSE(fs::exists(path));
  }
  SECTION("A file was added outside Holder") {
    f.db.exec("DELETE FROM claims;");
    CHECK_THROWS_AS(f.records.save(f.id, {}, {withdrawn}), ConflictError);
    f.rebuild();
  }
  SECTION("The spelling has changed on disk") {
    body["value"]["text"] = "Edited elsewhere";
    f.files.write_file(path, body.dump());
    CHECK_THROWS_AS(f.records.save(f.id, {}, {withdrawn}), ConflictError);
    CHECK(f.files.read_file(path) == body.dump());
  }
  SECTION("An invalid record aborts the whole rebuild") {
    const auto broken = [&] {
      SECTION("Newer version") { body["version"] = 2; }
      SECTION("Foreign project") { body["project_id"] = uuid_v4(); }
      SECTION("Misplaced claim") { body["claim_id"] = uuid_v4(); }
      SECTION("Unexpected field") { body["value"]["extra"] = true; }
      SECTION("Truncated JSON") { return std::string("{"); }
      return body.dump();
    }();
    f.files.write_file(path, broken);
    CHECK_THROWS(f.rebuild());
    CHECK_THROWS(f.records.save(f.id, {}, {withdrawn}));
    CHECK(f.files.read_file(path) == broken);
  }
  CHECK(f.head() == head);
  CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
  CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
}

TEST_CASE(
    "An exclusive claim end must fit signed Unix seconds on disk and on save",
    "[identities]"
) {
  People f;
  constexpr auto max_time = std::numeric_limits<std::int64_t>::max();
  f.name.validity = ClaimFrom{max_time - 1, 1};
  f.name.recorded_at = std::numeric_limits<std::int64_t>::min();
  const auto json = render_claim(f.name);
  CHECK(parse_claim(json) == f.name);
  auto body = nlohmann::json::parse(json);
  body["validity"]["valid_from"] = max_time;
  CHECK_THROWS(parse_claim(body.dump()));
  f.name.validity = ClaimFrom{max_time, 1};
  CHECK_THROWS(f.records.save(f.id, {f.alice}, {f.name}));
  f.name.validity = ClaimFrom{0, 0};
  CHECK_THROWS(render_claim(f.name));
  body["validity"] = nullptr;
  body["recorded_at"] = 0.25;
  CHECK_THROWS(parse_claim(body.dump()));
  body["recorded_at"] = static_cast<std::uint64_t>(max_time) + 1;
  CHECK_THROWS(parse_claim(body.dump()));
  CHECK_THROWS(parse_claim("{\"version\":1," + json.substr(1)));
  CHECK_THROWS(parse_claim(json + '\0' + "trailing content"));
  CHECK_THROWS(identity_rel_path("../not-an-id"));
  CHECK_THROWS(claim_rel_path("A. Smith"));
  CHECK_FALSE(f.records.get(f.id, f.alice.identity_id));
}

TEST_CASE("A failed save rolls back the entire identity change", "[identities]") {
  People f;
  const auto head = f.head();
  SECTION("The claim is written but a file blocks the directory for the identity") {
    f.files.write_file(f.root / "identities", "unrelated");
    REQUIRE_THROWS(f.records.save(f.id, {f.alice}, {f.name}));
    CHECK(f.files.read_file(f.root / "identities") == "unrelated");
  }
  SECTION("SQLite refuses the transaction after the Git commit") {
    sqlite3_commit_hook(
        f.db.handle(),
        [](void*) {
          return 1;
        },
        nullptr
    );
    REQUIRE_THROWS(f.records.save(f.id, {f.alice}, {f.name}));
    sqlite3_commit_hook(f.db.handle(), nullptr, nullptr);
    CHECK_FALSE(fs::exists(f.root / identity_rel_path(f.alice.identity_id)));
  }
  CHECK_FALSE(card::CardMutation::pending(f.root));
  CHECK_FALSE(fs::exists(f.root / claim_rel_path(f.name.claim_id)));
  CHECK_FALSE(f.records.get(f.id, f.alice.identity_id));
  CHECK_FALSE(f.records.get_claim(f.id, f.name.claim_id));
  CHECK(f.head() == head);
}

TEST_CASE("Recovery ignores temporary files left before an atomic rename", "[identities]") {
  for (const std::string mode : {"plain", "encrypted_git"}) {
    People f(mode);
    f.records.save(f.id, {f.alice}, {f.name});
    for (const auto& path :
         {identity_rel_path(f.alice.identity_id), claim_rel_path(f.name.claim_id)}) {
      CAPTURE(mode, path);
      const auto bytes = f.files.read_file(f.root / path);
      const auto temporary = (f.root / path).parent_path() / (".holder-write-" + uuid_v4());
      {
        git::RealGitOps repo;
        auto guard = repo.lock_operation(f.root);
        repo.open_for_writing(f.root);
        card::CardMutation mutation(f.files, f.root, {path}, {{path, bytes}});
        mutation.begin();
        // Simulate a crash part way through writing the temporary file, before replacement.
        f.files.write_file(temporary, bytes.substr(0, bytes.size() / 2));
      }
      REQUIRE(card::CardMutation::pending(f.root));
      CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
      CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
      CHECK_FALSE(card::CardMutation::pending(f.root));
      CHECK(fs::exists(temporary));
    }
  }
}

TEST_CASE("The first read after a crash settles an interrupted identity rename", "[identities]") {
  for (const std::string mode : {"plain", "encrypted_git"}) {
    for (bool committed : {false, true}) {
      CAPTURE(mode, committed);
      People f(mode);
      f.records.save(f.id, {f.alice}, {f.name});
      const auto before = f.head();
      auto person = f.alice;
      auto alias = f.name;
      alias.claim_id = uuid_v7();
      alias.value = ClaimText{"New name"};
      person.preferred_name_claim_id = alias.claim_id;
      const auto identity_path = identity_rel_path(person.identity_id);
      const auto name_path = claim_rel_path(alias.claim_id);
      const auto encode = [&](const std::string& json) {
        if (mode == "plain") return json;
        return privacy::encrypt_project_blob(f.id, *f.project.project_key_id, json);
      };
      const auto person_bytes = encode(render_identity(person));
      const auto name_bytes = encode(render_claim(alias));
      {
        git::RealGitOps repo;
        auto guard = repo.lock_operation(f.root);
        repo.open_for_writing(f.root);
        card::CardMutation mutation(
            f.files,
            f.root,
            {identity_path, name_path},
            {{identity_path, person_bytes}, {name_path, name_bytes}}
        );
        mutation.begin();
        repo.write_file(name_path, name_bytes);
        repo.write_file(identity_path, person_bytes);
        repo.stage_paths({identity_path, name_path});
        if (committed) repo.commit("Update identities and claims");
        // No finish or rollback. Only the journal, the index and the worktree survive restart.
      }
      REQUIRE(card::CardMutation::pending(f.root));
      if (mode == "encrypted_git")
        CHECK(
            f.files.read_file(f.root / ".git/holder-card-mutation").find("New name") ==
            std::string::npos
        );
      f.db.close();
      f.db.open(f.dir / "holder.db");
      IdentityStore restarted(f.db);
      CHECK(restarted.get(f.id, person.identity_id) == (committed ? person : f.alice));
      CHECK(restarted.get_claim(f.id, alias.claim_id).has_value() == committed);
      CHECK(restarted.find_by_name(f.id, "new name").empty() != committed);
      CHECK(fs::exists(f.root / name_path) == committed);
      CHECK((f.head() != before) == committed);
      CHECK_FALSE(card::CardMutation::pending(f.root));
    }
  }
}

TEST_CASE("A checkout with people can be newer than the local database", "[identities][rebuild]") {
  People f("encrypted_git");
  f.records.save(f.id, {f.alice}, {f.name});
  f.db.exec("DROP TABLE claim_name_words; DROP TABLE claims; DROP TABLE identities; "
            "UPDATE schema_version SET version=20;");
  SECTION("First read after an in-place migration") {
    test::EnvGuard locked{"HOLDER_TEST_KEYSTORE_DIR", (f.dir / "empty").string()};
    REQUIRE(platform::Migrations::migrate_to_latest(f.db));
    CHECK_THROWS_AS(f.records.get(f.id, f.alice.identity_id), privacy::PrivacyError);
  }
  SECTION("Replace the database directly from project files") {
    SECTION("The schema is still at v20") {}
    SECTION("The schema was upgraded but the project has not been read yet") {
      REQUIRE(platform::Migrations::migrate_to_latest(f.db));
    }
    f.db.close();
    platform::DatabaseRebuildRequest request;
    request.database_path = f.dir / "holder.db";
    request.backup_root = f.dir / "backups";
    request.schema_sql = f.files.read_file(SCHEMA_SQL_PATH);
    request.project_roots = {f.root};
    REQUIRE_NOTHROW(platform::rebuild_database_projection(request));
    f.db.open(request.database_path);
  }
  CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
  CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
  CHECK(f.records.find_by_name(f.id, "Amélie Strauss") == std::vector<Identity>{f.alice});
}

TEST_CASE(
    "An offline database rebuild accounts for a committed identity save after interruption",
    "[identities][rebuild]"
) {
  People f;
  const auto path = identity_rel_path(f.alice.identity_id);
  f.alice.preferred_name_claim_id.reset();
  const auto bytes = render_identity(f.alice);
  {
    git::RealGitOps repo;
    auto guard = repo.lock_operation(f.root);
    repo.open_for_writing(f.root);
    card::CardMutation mutation(f.files, f.root, {path}, {{path, bytes}});
    mutation.begin();
    repo.write_file(path, bytes);
    repo.stage_path(path);
    repo.commit("Update identities and claims");
  }
  f.db.close();
  platform::DatabaseRebuildRequest request;
  request.database_path = f.dir / "holder.db";
  request.backup_root = f.dir / "backups";
  request.schema_sql = f.files.read_file(SCHEMA_SQL_PATH);
  request.project_roots = {f.root};
  SECTION("A failed validation leaves the save recoverable on the next attempt") {
    request.hooks.validate_rebuilt = [](platform::Db&) {
      throw std::runtime_error("stop before install");
    };
    CHECK_THROWS(platform::rebuild_database_projection(request));
    CHECK(card::CardMutation::pending(f.root));
    request.hooks.validate_rebuilt = {};
  }
  SECTION("Rebuild before the first read") {}
  REQUIRE_NOTHROW(platform::rebuild_database_projection(request));
  CHECK_FALSE(card::CardMutation::pending(f.root));
  f.db.open(request.database_path);
  CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
}

TEST_CASE("Damaged identity index rows are reported as stored data errors", "[identities][capi]") {
  People f;
  f.name.value = ClaimText{"  Amélie Strauss\t"};
  f.records.save(f.id, {f.alice}, {f.name});
  f.rebuild();
  REQUIRE(f.records.find_by_name(f.id, "AMÉLIE STRAUSS") == std::vector<Identity>{f.alice});
  REQUIRE(f.records.get_claim(f.id, f.name.claim_id) == f.name);
  const auto head = f.head();
  index::FtsIndexer fts(f.db);
  holder_context context(f.db, fts);
  std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  REQUIRE(arena);
  f.db.exec("UPDATE claims SET record_json = '{'; UPDATE identities SET record_json = '{}';");
  const holder_identity* person = nullptr;
  const holder_claim* claim = nullptr;
  CHECK(
      holder_get_identity(
          &context,
          f.id.c_str(),
          f.alice.identity_id.c_str(),
          arena.get(),
          &person,
          nullptr
      ) == HOLDER_ERROR_DATA_CORRUPTED
  );
  CHECK(
      holder_get_claim(
          &context,
          f.id.c_str(),
          f.name.claim_id.c_str(),
          arena.get(),
          &claim,
          nullptr
      ) == HOLDER_ERROR_DATA_CORRUPTED
  );
  CHECK(f.head() == head);
  f.rebuild();
  CHECK(f.records.get(f.id, f.alice.identity_id) == f.alice);
  CHECK(f.records.get_claim(f.id, f.name.claim_id) == f.name);
}

TEST_CASE("The C API keeps names and citations through project rebuilds", "[identities][capi]") {
  People f("encrypted_git");
  index::FtsIndexer fts(f.db);
  holder_context context(f.db, fts);
  std::unique_ptr<holder_arena, decltype(&holder_arena_free)> storage(
      holder_arena_new(),
      holder_arena_free
  );
  auto* arena = storage.get();
  REQUIRE(arena);
  const auto* project = f.id.c_str();
  const holder_identity* person = nullptr;
  REQUIRE(holder_create_identity(&context, project, arena, &person, nullptr) == HOLDER_OK);
  const auto* id = person->identity_id;
  CHECK_FALSE(person->preferred_name_claim_id);
  const holder_claim_text spelling{HOLDER_CLAIM_TEXT_KIND_TEXT, "Alice"};
  holder_new_claim name{};
  name.subject = {HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_IDENTITY, id};
  name.property = "known_as";
  name.value.tag = HOLDER_CLAIM_VALUE_CLAIM_TEXT;
  name.value.value.claim_text = &spelling;
  const holder_claim* claim = nullptr;
  REQUIRE(holder_add_claim(&context, project, &name, arena, &claim, nullptr) == HOLDER_OK);
  const auto* name_id = claim->claim_id;
  holder_preferred_name choice{nullptr, name_id};
  REQUIRE(
      holder_set_preferred_name(&context, project, id, &choice, arena, &person, nullptr) ==
      HOLDER_OK
  );
  auto head = f.head();
  REQUIRE(
      holder_set_preferred_name(&context, project, id, &choice, arena, &person, nullptr) ==
      HOLDER_ERROR_CONFLICT
  );
  CHECK(f.head() == head);

  f.rebuild();
  REQUIRE(holder_get_identity(&context, project, id, arena, &person, nullptr) == HOLDER_OK);
  REQUIRE(person->preferred_name_claim_id);
  CHECK(std::string(person->preferred_name_claim_id) == name_id);
  const holder_identity_page* page = nullptr;
  REQUIRE(
      holder_list_identities(&context, project, "alice", nullptr, nullptr, arena, &page, nullptr) ==
      HOLDER_OK
  );
  REQUIRE(page->items.count == 1);
  CHECK(std::string(page->items.items[0].identity_id) == id);
  const holder_identity_search_hit_page* matches = nullptr;
  const auto search = [&] {
    return holder_search_identities(
        &context,
        project,
        " ALi ",
        nullptr,
        nullptr,
        arena,
        &matches,
        nullptr
    );
  };
  REQUIRE(search() == HOLDER_OK);
  REQUIRE(matches->items.count == 1);
  const auto& hit = matches->items.items[0];
  CHECK(std::string(hit.identity_id) == id);
  REQUIRE(hit.matched_name);
  CHECK(std::string(hit.matched_name->claim_id) == name_id);
  CHECK(hit.matched_name->preferred);
  CHECK_FALSE(hit.matched_name->spelling_variant);
  CHECK(hit.cards.count == 0);
  REQUIRE(holder_withdraw_claim(&context, project, name_id, arena, &claim, nullptr) == HOLDER_OK);
  head = f.head();
  REQUIRE(holder_withdraw_claim(&context, project, name_id, arena, &claim, nullptr) == HOLDER_OK);
  CHECK(f.head() == head);

  f.rebuild();
  REQUIRE(holder_get_claim(&context, project, name_id, arena, &claim, nullptr) == HOLDER_OK);
  CHECK(claim->withdrawn);
  REQUIRE(claim->value.tag == HOLDER_CLAIM_VALUE_CLAIM_TEXT);
  CHECK(std::string(claim->value.value.claim_text->text) == "Alice");
  const holder_claim_page* claims = nullptr;
  REQUIRE(
      holder_list_claims(
          &context,
          project,
          HOLDER_LIST_CLAIMS_OBJECT_TYPE_IDENTITY,
          id,
          HOLDER_LIST_CLAIMS_SCOPE_ABOUT,
          nullptr,
          nullptr,
          arena,
          &claims,
          nullptr
      ) == HOLDER_OK
  );
  REQUIRE(claims->items.count == 1);
  CHECK(claims->items.items[0].withdrawn);
  CHECK(claims->next_cursor == nullptr);
  REQUIRE(
      holder_list_identities(&context, project, "Alice", nullptr, nullptr, arena, &page, nullptr) ==
      HOLDER_OK
  );
  CHECK(page->items.count == 0);
  REQUIRE(search() == HOLDER_OK);
  CHECK(matches->items.count == 0);
}
} // namespace
