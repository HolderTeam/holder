#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "capi/Context.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "message/HolderMessage.h"
#include "model/Project.h"
#include "platform/Db.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"

#include <git2.h>
#include <holder/holder_api.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>

// These tests replace a card's text without a base revision.
static const bool kOverwrite = true;

namespace {

// A recovery token the privacy layer made, as the recovery.key message a device would send.
std::string as_message(const std::string& token) {
  holder::message::Envelope envelope;
  envelope.type = holder::message::kRecoveryKey;
  envelope.payload = nlohmann::json::parse(token);
  return holder::message::write(envelope);
}

std::string schema_sql() {
  std::ifstream in(SCHEMA_SQL_PATH);
  REQUIRE(in.is_open());
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void init_bare_repo(const std::filesystem::path& path) {
  git_libgit2_init();
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, path.string().c_str(), 1) == 0);
  git_repository_free(repo);
  git_libgit2_shutdown();
}

void seed_encrypted_project(
    const std::filesystem::path& data_dir,
    const std::filesystem::path& root,
    const std::filesystem::path& remote
) {
  const auto db_path = data_dir / "server" / "holder.db";
  std::filesystem::create_directories(db_path.parent_path());
  holder::platform::Db db;
  db.open(db_path);
  db.exec(schema_sql());
  holder::model::Project project;
  project.project_id = "project-1";
  project.name = "Synced Notes";
  project.root_path = root.string();
  project.git_remote_url = remote.string();
  project.privacy_mode = "encrypted_git";
  project.created_at = 10;
  project.updated_at = 20;
  holder::project::ProjectRepo repo(db);
  repo.create(project);
  holder::git::RealGitOps git;
  holder::privacy::ensure_encrypted_project_ready(
      git,
      repo,
      project.project_id,
      project.root_path,
      std::nullopt,
      20,
      [] {
        return "key-project-1";
      }
  );
}

struct Fixture {
  std::filesystem::path data_dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keystore{"HOLDER_TEST_KEYSTORE_DIR", (data_dir / "keystore").string()};
  std::filesystem::path remote = data_dir / "remote";
  holder_context* source = nullptr;
  holder_context* target = nullptr;
  holder_arena* arena = holder_arena_new();
  holder_error* error = nullptr;
  std::string project_id;
  std::string token;

  Fixture() {
    init_bare_repo(remote);
    const auto schema = schema_sql();
    seed_encrypted_project(data_dir, data_dir / "repo", remote);
    REQUIRE(
        holder_context_open(data_dir.string().c_str(), schema.c_str(), &source, &error) == HOLDER_OK
    );
    project_id = "project-1";
    holder_recovery_token_export_request export_request{"velvet badger lantern"};
    const holder_project_recovery_token_export_result* exported = nullptr;
    REQUIRE(
        holder_export_project_recovery_token(
            source,
            project_id.c_str(),
            &export_request,
            arena,
            &exported,
            &error
        ) == HOLDER_OK
    );
    token = exported->recovery_token;
    const auto target_dir = holder::test::make_temp_dir();
    REQUIRE(
        holder_context_open(target_dir.string().c_str(), schema.c_str(), &target, &error) ==
        HOLDER_OK
    );
  }

  ~Fixture() {
    holder_context_destroy(target);
    holder_context_destroy(source);
    holder_error_destroy(error);
    holder_arena_free(arena);
  }

  const holder_recovery_token_global_import_result* restore() {
    holder_recovery_token_import_request request{"velvet badger lantern", token.c_str()};
    const holder_recovery_token_global_import_result* result = nullptr;
    const auto status =
        holder_import_recovery_token_global(target, &request, arena, &result, &error);
    INFO((error ? holder_error_message(error) : "no import error"));
    REQUIRE(status == HOLDER_OK);
    return result;
  }

  std::string add_card(const char* content = "hidden") {
    holder_new_card request{};
    request.title = "Secret";
    request.content = content;
    const holder_card* card = nullptr;
    REQUIRE(
        holder_create_card(source, project_id.c_str(), &request, arena, &card, &error) == HOLDER_OK
    );
    return card->card_id;
  }

  void push() {
    holder_push_options options{};
    const holder_sync_result* result = nullptr;
    REQUIRE(
        holder_push_project(source, project_id.c_str(), &options, arena, &result, &error) ==
        HOLDER_OK
    );
    REQUIRE(result->push.status == HOLDER_PUSH_PHASE_STATUS_PUSHED);
  }
};

} // namespace

TEST_CASE(
    "Recovery token import registers a recovered project and restores a forgotten identity",
    "[capi][recovery-registry]"
) {
  Fixture f;
  const auto id = f.add_card();
  f.push();
  f.target->registry_path = f.target->data_dir / "recovered-projects.json";
  holder::core::ProjectRegistry registry(f.target->registry_path);
  CHECK(registry.roots().empty());
  const auto* imported = f.restore();
  CHECK(imported->project_created);
  const auto project = holder::project::ProjectRepo(f.target->db).get(f.project_id);
  REQUIRE(project.has_value());
  auto roots = registry.roots();
  REQUIRE(roots.size() == 1);
  CHECK(std::filesystem::equivalent(roots[0], project->root_path));
  registry.forget(*project);
  REQUIRE(registry.roots().empty());
  // An ordinary refresh may not undo a deliberate removal, but explicit token
  // import is authorized to restore the identity to this device's registry.
  registry.remember({*project});
  CHECK(registry.roots().empty());
  const auto* retried = f.restore();
  CHECK_FALSE(retried->project_created);
  roots = registry.roots();
  REQUIRE(roots.size() == 1);
  CHECK(std::filesystem::equivalent(roots[0], project->root_path));
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  CHECK(std::string(card->content) == "hidden");
}

TEST_CASE("An exported recovery key names no project outside its encryption", "[capi][recovery]") {
  Fixture f;
  const auto message = nlohmann::json::parse(f.token);
  CHECK(message["format"] == "holder-message");
  CHECK(message["type"] == "recovery.key");
  CHECK_FALSE(message.contains("project"));
  CHECK(f.token.find("project-1") == std::string::npos);
}

TEST_CASE(
    "Generated sync exposes failed pulls and up-to-date pushes",
    "[capi][broad-sync-results]"
) {
  Fixture f;
  f.add_card();
  holder_push_options options{};
  const holder_sync_result* result = nullptr;
  SECTION("a repeated push reports up to date") {
    f.push();
    REQUIRE(
        holder_push_project(f.source, f.project_id.c_str(), &options, f.arena, &result, &f.error) ==
        HOLDER_OK
    );
    REQUIRE(result != nullptr);
    CHECK(result->push.status == HOLDER_PUSH_PHASE_STATUS_UP_TO_DATE);
    CHECK(result->status == HOLDER_SYNC_RESULT_STATUS_SUCCEEDED);
  }
  SECTION("an empty remote has nothing to pull and takes the first push") {
    REQUIRE(
        holder_sync_project(f.source, f.project_id.c_str(), &options, f.arena, &result, &f.error) ==
        HOLDER_OK
    );
    REQUIRE(result != nullptr);
    CHECK(result->pull.status == HOLDER_PULL_PHASE_STATUS_SUCCEEDED);
    CHECK(result->push.status == HOLDER_PUSH_PHASE_STATUS_PUSHED);
    CHECK(result->status == HOLDER_SYNC_RESULT_STATUS_SUCCEEDED);
  }
  SECTION("an unreachable remote reports a failed pull") {
    std::filesystem::remove_all(f.remote);
    REQUIRE(
        holder_sync_project(f.source, f.project_id.c_str(), &options, f.arena, &result, &f.error) ==
        HOLDER_OK
    );
    REQUIRE(result != nullptr);
    CHECK(result->pull.status == HOLDER_PULL_PHASE_STATUS_FAILED);
    REQUIRE(result->pull.error_message != nullptr);
    CHECK(std::string(result->pull.error_message).size() > 0);
  }
}

TEST_CASE(
    "Recovery import reports a corrupt Git index and can be retried after repair",
    "[capi][broad-recovery-metrics]"
) {
  Fixture f;
  const auto id = f.add_card();
  f.push();
  f.restore();
  const auto project = holder::project::ProjectRepo(f.target->db).get(f.project_id);
  REQUIRE(project.has_value());
  // Force a checkout. An up-to-date pull need not read the Git index.
  f.add_card();
  f.push();
  const auto index = std::filesystem::path(project->root_path) / ".git/index";
  std::filesystem::rename(index, index.string() + ".saved");
  {
    std::ofstream corrupt(index, std::ios::binary);
    corrupt << "not an index";
  }
  const auto* failed = f.restore();
  REQUIRE(failed->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED);
  REQUIRE(failed->pull_error != nullptr);
  CHECK(std::string(failed->pull_error).find("index") != std::string::npos);
  REQUIRE(std::filesystem::remove(index));
  std::filesystem::rename(index.string() + ".saved", index);
  const auto* retried = f.restore();
  CHECK(retried->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED);
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  CHECK(std::string(card->content) == "hidden");
}

TEST_CASE(
    "Recovery token import reports a locked remote config while keeping the restored key usable",
    "[capi][recovery-import-failures]"
) {
  Fixture f;
  const auto id = f.add_card();
  f.push();
  f.restore();
  const auto project = holder::project::ProjectRepo(f.target->db).get(f.project_id);
  REQUIRE(project.has_value());
  holder::git::GitRepo git;
  git.open_existing(project->root_path);
  // Force a config update: an already-correct remote needs no write or lock.
  git.set_remote("origin", (f.data_dir / "old-remote.git").string());
  const auto head = git.head_oid();
  const auto lock_path = std::filesystem::path(project->root_path) / ".git/config.lock";
  {
    std::ofstream lock(lock_path);
    REQUIRE(lock.is_open());
    lock << "another Git writer\n";
  }
  const auto* result = f.restore();
  CHECK_FALSE(result->project_created);
  CHECK(result->remote_hint_present);
  CHECK_FALSE(result->remote_configured);
  REQUIRE(result->remote_error != nullptr);
  CHECK(std::string(result->remote_error).size() > 0);
  CHECK(
      result->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_NOT_ATTEMPTED
  );
  CHECK(result->pull_error == nullptr);
  CHECK(git.head_oid() == head);
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  CHECK(std::string(card->content) == "hidden");
  REQUIRE(std::filesystem::remove(lock_path));
  const auto* retried = f.restore();
  CHECK_FALSE(retried->project_created);
  CHECK(retried->remote_configured);
  CHECK(retried->remote_error == nullptr);
  CHECK(retried->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED);
}

TEST_CASE(
    "Recovery token import preserves a divergent local encrypted edit as a conflicted copy",
    "[capi][recovery-import-failures]"
) {
  Fixture f;
  const auto id = f.add_card();
  f.push();
  f.restore();
  const auto edit = [&](holder_context* context, const char* content) {
    holder_card_update update{};
    update.overwrite = &kOverwrite;
    update.content = content;
    const holder_card* result = nullptr;
    REQUIRE(
        holder_update_card(
            context,
            f.project_id.c_str(),
            id.c_str(),
            &update,
            f.arena,
            &result,
            &f.error
        ) == HOLDER_OK
    );
    REQUIRE(std::string(result->content) == content);
  };
  edit(f.target, "Local edit to preserve");
  edit(f.source, "Remote edit to retain");
  f.push();
  const auto* imported = f.restore();
  INFO((imported->pull_error ? imported->pull_error : "no pull error"));
  CHECK_FALSE(imported->project_created);
  CHECK(imported->remote_configured);
  REQUIRE(
      imported->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  const auto cards = holder::card::CardRepo(f.target->db).list_all(f.project_id);
  REQUIRE(cards.size() == 2);
  bool original = false;
  bool copy = false;
  for (const auto& record : cards) {
    const holder_card* card = nullptr;
    REQUIRE(
        holder_get_card(
            f.target,
            f.project_id.c_str(),
            record.card_id.c_str(),
            f.arena,
            &card,
            &f.error
        ) == HOLDER_OK
    );
    if (record.card_id == id) {
      CHECK(std::string(card->content) == "Remote edit to retain");
      CHECK(std::string(card->title) == "Secret");
      original = true;
    } else {
      CHECK(std::string(card->content) == "Local edit to preserve");
      CHECK(std::string(card->title) == "Secret (conflicted copy)");
      copy = true;
    }
  }
  CHECK(original);
  CHECK(copy);
  const holder_project_encryption_check* safety = nullptr;
  REQUIRE(
      holder_check_project_encryption(f.target, f.project_id.c_str(), f.arena, &safety, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(safety != nullptr);
  INFO(safety->check.message);
  CHECK(safety->check.ok);
  // Importing again does not create a second copy of the already-resolved edit.
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  CHECK(holder::card::CardRepo(f.target->db).list_all(f.project_id).size() == 2);
}

TEST_CASE("Offline recovery preserves the scheme for new cards", "[capi][privacy]") {
  Fixture f;
  auto scheme = holder::model::IdScheme::Uuid7;
  bool legacy_token = false;
  SECTION("UUIDv7") {}
  SECTION("explicit UUIDv4") { scheme = holder::model::IdScheme::Uuid4; }
  SECTION("legacy token without a scheme") {
    scheme = holder::model::IdScheme::Uuid4;
    legacy_token = true;
  }

  holder::project::ProjectRepo source_repo(f.source->db);
  source_repo.update_id_scheme(f.project_id, scheme, 21);
  source_repo.update_git_remote(f.project_id, std::nullopt, 21);
  if (legacy_token) {
    const auto project = source_repo.get(f.project_id).value();
    f.token = as_message(holder::privacy::export_recovery_token(
        f.project_id,
        *project.project_key_id,
        "velvet badger lantern"
    ));
  } else {
    const holder_recovery_token_export_request request{"velvet badger lantern"};
    const holder_project_recovery_token_export_result* exported = nullptr;
    REQUIRE(
        holder_export_project_recovery_token(
            f.source,
            f.project_id.c_str(),
            &request,
            f.arena,
            &exported,
            &f.error
        ) == HOLDER_OK
    );
    f.token = exported->recovery_token;
  }

  const auto* result = f.restore();
  REQUIRE(result->project_created);
  REQUIRE_FALSE(result->remote_hint_present);
  const auto project = holder::project::ProjectRepo(f.target->db).get(f.project_id).value();
  CHECK(project.id_scheme == scheme);
  CHECK(holder::project::read_project_manifest(project.root_path).id_scheme == scheme);
  holder_new_card request{};
  request.title = "Created after recovery";
  const holder_card* card = nullptr;
  REQUIRE(
      holder_create_card(f.target, f.project_id.c_str(), &request, f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string_view(card->card_id).size() == 36);
  CHECK(card->card_id[14] == (scheme == holder::model::IdScheme::Uuid7 ? '7' : '4'));
}

TEST_CASE(
    "Generated recovery token import configures and pulls its remote hint",
    "[capi][privacy]"
) {
  Fixture f;
  const std::string card_id = f.add_card("hidden #recovered");
  const auto linked_id = f.add_card("linked note");
  holder_new_link link{};
  link.target_type = HOLDER_NEW_LINK_TARGET_TYPE_CARD;
  link.target_id = linked_id.c_str();
  const holder_link* added = nullptr;
  REQUIRE(
      holder_add_card_link(
          f.source,
          f.project_id.c_str(),
          card_id.c_str(),
          &link,
          f.arena,
          &added,
          &f.error
      ) == HOLDER_OK
  );
  auto source = holder::project::ProjectRepo(f.source->db).get(f.project_id).value();
  // A token from before schemes were included still recovers the remote manifest's scheme.
  f.token = as_message(holder::privacy::export_recovery_token(
      f.project_id,
      *source.project_key_id,
      "velvet badger lantern",
      source.name,
      source.git_remote_url
  ));
  source.name = "Renamed after export";
  holder::git::RealGitOps metadata_git;
  holder::project::write_project_manifest(metadata_git, source);
  metadata_git.commit("Update remote project settings");
  f.push();
  const auto* result = f.restore();
  INFO("recovery pull: " << (result->pull_error ? result->pull_error : "no error"));
  REQUIRE(result->project_created);
  REQUIRE(result->remote_hint_present);
  REQUIRE(result->remote_configured);
  REQUIRE(result->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED);
  const auto recovered = holder::project::ProjectRepo(f.target->db).get(f.project_id).value();
  const auto durable = holder::project::read_project_manifest(recovered.root_path);
  CHECK(durable.name == source.name);
  CHECK(recovered.id_scheme == holder::model::IdScheme::Uuid7);
  CHECK(recovered.id_scheme == durable.id_scheme);
  holder::git::GitRepo source_git;
  source_git.open_existing(source.root_path);
  holder::git::GitRepo target_git;
  target_git.open_existing(recovered.root_path);
  CHECK(target_git.head_oid() == source_git.head_oid());
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), card_id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(card->content) == "hidden #recovered");
  const holder_link_list* links = nullptr;
  REQUIRE(
      holder_list_card_links(
          f.target,
          f.project_id.c_str(),
          card_id.c_str(),
          false,
          f.arena,
          &links,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(links->count == 1);
  CHECK(std::string(links->items[0].target_id) == linked_id);
  const holder_tag_count_list* tags = nullptr;
  REQUIRE(
      holder_list_project_tags(f.target, f.project_id.c_str(), f.arena, &tags, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(tags->count == 1);
  CHECK(std::string(tags->items[0].tag) == "recovered");
  const holder_search_card_list* hits = nullptr;
  REQUIRE(
      holder_search_cards(
          f.target,
          f.project_id.c_str(),
          "hidden",
          nullptr,
          0,
          f.arena,
          &hits,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(hits->count == 1);
  CHECK(std::string(hits->items[0].card_id) == card_id);
}

TEST_CASE(
    "Generated recovery token import retries after an empty remote gains content",
    "[capi][privacy]"
) {
  Fixture f;
  const auto* result = f.restore();
  REQUIRE(result->remote_configured);
  REQUIRE(result->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED);
  REQUIRE(result->pull_error != nullptr);
  const auto project = holder::project::ProjectRepo(f.target->db).get(f.project_id).value();
  const std::filesystem::path root = project.root_path;
  CHECK(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));
  CHECK_FALSE(holder::project::has_project_manifest(root));
  holder::git::GitRepo git;
  git.open_existing(root);
  CHECK_FALSE(git.head_oid());

  // A token exported before the remote was configured must not start local history.
  REQUIRE(project.project_key_id.has_value());
  const auto earlier_token = as_message(holder::privacy::export_recovery_token(
      f.project_id,
      *project.project_key_id,
      "velvet badger lantern"
  ));
  const holder_recovery_token_import_request earlier_request{
      "velvet badger lantern",
      earlier_token.c_str()
  };
  REQUIRE(
      holder_import_recovery_token_global(f.target, &earlier_request, f.arena, &result, &f.error) ==
      HOLDER_OK
  );
  CHECK(
      result->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_NOT_ATTEMPTED
  );
  CHECK_FALSE(git.head_oid());

  holder_new_card waiting_request{};
  waiting_request.title = "Written while waiting";
  const holder_card* written = nullptr;
  REQUIRE(
      holder_create_card(
          f.target,
          f.project_id.c_str(),
          &waiting_request,
          f.arena,
          &written,
          &f.error
      ) == HOLDER_OK
  );
  const std::string written_id = written->card_id;

  // Corrected while it waits, which its files can't say yet.
  holder_project_update renamed{};
  renamed.name = "Renamed while waiting";
  const holder_project* updated = nullptr;
  REQUIRE(
      holder_update_project(
          f.target,
          f.project_id.c_str(),
          &renamed,
          f.arena,
          &updated,
          &f.error
      ) == HOLDER_OK
  );

  const auto target_dir = f.target->data_dir;
  const auto schema = schema_sql();
  holder_context_destroy(f.target);
  f.target = nullptr;
  const holder_database_rebuild_report* report = nullptr;
  // It opens again as it was, whether from the old database or without one.
  SECTION("the database is rebuilt while it waits") {
    const auto status = holder_database_rebuild(
        target_dir.string().c_str(),
        schema.c_str(),
        false,
        f.arena,
        &report,
        &f.error
    );
    INFO((f.error ? holder_error_message(f.error) : "no error"));
    REQUIRE(status == HOLDER_OK);
  }
  SECTION("the database is lost while it waits") {
    for (const auto* file : {"holder.db", "holder.db-wal", "holder.db-shm"})
      std::filesystem::remove(target_dir / "server" / file);
  }
  const auto reopened =
      holder_context_open(target_dir.string().c_str(), schema.c_str(), &f.target, &f.error);
  INFO((f.error ? holder_error_message(f.error) : "no error"));
  REQUIRE(reopened == HOLDER_OK);
  const auto kept = holder::project::ProjectRepo(f.target->db).get(f.project_id);
  REQUIRE(kept);
  CHECK(kept->name == "Renamed while waiting");
  CHECK(kept->git_remote_url == project.git_remote_url);
  CHECK(kept->project_key_id == project.project_key_id);
  CHECK(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));
  REQUIRE(
      holder_get_card(
          f.target,
          f.project_id.c_str(),
          written_id.c_str(),
          f.arena,
          &written,
          &f.error
      ) == HOLDER_OK
  );

  const std::string card_id = f.add_card();
  f.push();
  const holder_sync_result* pulled = nullptr;
  REQUIRE(
      holder_pull_project(f.target, f.project_id.c_str(), f.arena, &pulled, &f.error) == HOLDER_OK
  );
  INFO("retry pull: " << (pulled->pull.error_message ? pulled->pull.error_message : "no error"));
  REQUIRE(pulled->pull.status == HOLDER_PULL_PHASE_STATUS_SUCCEEDED);
  CHECK_FALSE(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));
  CHECK(holder::project::read_project_manifest(root).project_id == f.project_id);
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), card_id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(card->content) == "hidden");

  holder_context_destroy(f.target);
  f.target = nullptr;
  REQUIRE(
      holder_database_rebuild(
          target_dir.string().c_str(),
          schema.c_str(),
          false,
          f.arena,
          &report,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(
      holder_context_open(target_dir.string().c_str(), schema.c_str(), &f.target, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), card_id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  CHECK(std::string(card->content) == "hidden");
}

TEST_CASE("A project deleted and imported again is one project", "[capi][rebuild]") {
  Fixture f;
  const std::string card_id = f.add_card();
  f.push();
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  const auto first = holder::project::ProjectRepo(f.target->db).get(f.project_id).value();
  const holder_project* deleted = nullptr;
  REQUIRE(
      holder_delete_project(f.target, f.project_id.c_str(), f.arena, &deleted, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  const auto second = holder::project::ProjectRepo(f.target->db).get(f.project_id).value();
  REQUIRE(first.root_path != second.root_path);

  const auto target_dir = f.target->data_dir;
  holder_context_destroy(f.target);
  f.target = nullptr;
  SECTION("after an app update") {
    holder::platform::Db db;
    db.open(target_dir / "server" / "holder.db");
    db.exec("UPDATE schema_version SET version = version - 1;");
  }
  SECTION("after the database is lost") {
    for (const auto* file : {"holder.db", "holder.db-wal", "holder.db-shm"})
      std::filesystem::remove(target_dir / "server" / file);
  }
  const auto schema = schema_sql();
  const auto reopened =
      holder_context_open(target_dir.string().c_str(), schema.c_str(), &f.target, &f.error);
  INFO((f.error ? holder_error_message(f.error) : "no error"));
  REQUIRE(reopened == HOLDER_OK);
  const auto projects = holder::project::ProjectRepo(f.target->db).list();
  REQUIRE(projects.size() == 1);
  CHECK(std::filesystem::equivalent(projects[0].root_path, second.root_path));
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), card_id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
}

TEST_CASE(
    "A recovered project's first pull joins the remote after changes made while it waited",
    "[capi][privacy]"
) {
  Fixture f;
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED
  );
  const std::filesystem::path root =
      holder::project::ProjectRepo(f.target->db).get(f.project_id).value().root_path;
  holder::git::GitRepo target_git;
  target_git.open_existing(root);

  std::optional<std::string> local_card_id;
  SECTION("changing the project's settings commits nothing") {
    holder_project_update change{};
    change.name = "Renamed while waiting";
    const holder_project* updated = nullptr;
    REQUIRE(
        holder_update_project(
            f.target,
            f.project_id.c_str(),
            &change,
            f.arena,
            &updated,
            &f.error
        ) == HOLDER_OK
    );
    CHECK(std::string(updated->name) == "Renamed while waiting");
    CHECK_FALSE(target_git.head_oid());
  }
  SECTION("a card created here is kept") {
    holder_new_card request{};
    request.title = "Written here";
    request.content = "before the first pull";
    const holder_card* card = nullptr;
    REQUIRE(
        holder_create_card(f.target, f.project_id.c_str(), &request, f.arena, &card, &f.error) ==
        HOLDER_OK
    );
    local_card_id = card->card_id;
    CHECK(target_git.head_oid());
  }

  const auto remote_card_id = f.add_card("from the other device");
  f.push();
  const holder_sync_result* pulled = nullptr;
  REQUIRE(
      holder_pull_project(f.target, f.project_id.c_str(), f.arena, &pulled, &f.error) == HOLDER_OK
  );
  INFO("pull: " << (pulled->pull.error_message ? pulled->pull.error_message : "no error"));
  REQUIRE(pulled->pull.status == HOLDER_PULL_PHASE_STATUS_SUCCEEDED);
  CHECK_FALSE(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));

  const auto content = [&](const std::string& card_id) {
    const holder_card* card = nullptr;
    REQUIRE(
        holder_get_card(
            f.target,
            f.project_id.c_str(),
            card_id.c_str(),
            f.arena,
            &card,
            &f.error
        ) == HOLDER_OK
    );
    return std::string(card->content);
  };
  CHECK(content(remote_card_id) == "from the other device");

  holder::git::GitRepo source_git;
  source_git.open_existing(f.data_dir / "repo");
  const auto remote_head = source_git.head_oid();
  REQUIRE(remote_head);
  CHECK(target_git.head_contains_commit(*remote_head));
  if (local_card_id) {
    CHECK(content(*local_card_id) == "before the first pull");
    // The joined history pushes, so the other device can pull the card written here.
    holder_push_options options{};
    const holder_sync_result* pushed = nullptr;
    REQUIRE(
        holder_push_project(f.target, f.project_id.c_str(), &options, f.arena, &pushed, &f.error) ==
        HOLDER_OK
    );
    CHECK(pushed->push.status == HOLDER_PUSH_PHASE_STATUS_PUSHED);
  } else {
    // This remote has no project manifest, so the pull writes one from the renamed row.
    CHECK(holder::project::read_project_manifest(root).name == "Renamed while waiting");
  }
}

TEST_CASE(
    "Recovery pull retries index reconciliation after a failed insert",
    "[capi][recovery-import-failures]"
) {
  Fixture f;
  const auto first = f.add_card();
  f.push();
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  const auto second = f.add_card();
  f.push();
  f.target->db.exec("CREATE TEMP TRIGGER reject_card_rebuild BEFORE INSERT ON cards "
                    "BEGIN SELECT RAISE(ABORT, 'recovery test rejects index insert'); END;");
  const auto* failed = f.restore();
  REQUIRE(failed->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED);
  REQUIRE(failed->pull_error != nullptr);
  CHECK(
      std::string(failed->pull_error).find("recovery test rejects index insert") !=
      std::string::npos
  );
  const holder_sync_state* state = nullptr;
  REQUIRE(
      holder_get_project_sync_state(f.target, f.project_id.c_str(), f.arena, &state, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(state->last_pull_status != nullptr);
  CHECK(std::string(state->last_pull_status) == "failed");
  const auto previous = holder::card::CardRepo(f.target->db).list_all(f.project_id);
  REQUIRE(previous.size() == 1);
  CHECK(previous.front().card_id == first);

  f.target->db.exec("DROP TRIGGER reject_card_rebuild;");
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.target, f.project_id.c_str(), second.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  CHECK(std::string(card->content) == "hidden");
}

TEST_CASE(
    "Generated project token import restores its key and rejects a wrong PIN",
    "[capi][privacy]"
) {
  Fixture f;
  const auto id = f.add_card();
  holder_recovery_token_import_request request{"velvet badger lantern", f.token.c_str()};
  const holder_project_recovery_token_import_result* result = nullptr;
  REQUIRE(
      holder_import_project_recovery_token(
          f.source,
          f.project_id.c_str(),
          &request,
          f.arena,
          &result,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(std::string(result->project_id) == f.project_id);
  request.pin = "wrong-pin";
  REQUIRE(
      holder_import_project_recovery_token(
          f.source,
          f.project_id.c_str(),
          &request,
          f.arena,
          &result,
          &f.error
      ) == HOLDER_ERROR_RECOVERY_TOKEN_INVALID
  );
  REQUIRE(f.error != nullptr);
  holder_error_destroy(f.error);
  f.error = nullptr;
  // A rejected import leaves the existing key usable.
  const holder_card* card = nullptr;
  REQUIRE(
      holder_get_card(f.source, f.project_id.c_str(), id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(card->content) == "hidden");
}

TEST_CASE("Generated explicit sync pulls and pushes through a local remote", "[capi][privacy]") {
  Fixture f;
  const auto id = f.add_card();
  f.push();
  f.restore();
  holder_card_update update{};
  update.overwrite = &kOverwrite;
  update.content = "Edited on the restored device";
  const holder_card* card = nullptr;
  REQUIRE(
      holder_update_card(
          f.target,
          f.project_id.c_str(),
          id.c_str(),
          &update,
          f.arena,
          &card,
          &f.error
      ) == HOLDER_OK
  );
  holder_push_options options{};
  const holder_sync_result* synced = nullptr;
  REQUIRE(
      holder_sync_project(f.target, f.project_id.c_str(), &options, f.arena, &synced, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(synced->project_id) == f.project_id);
  REQUIRE(std::string(synced->remote_url) == f.remote.string());
  REQUIRE(synced->pull.status == HOLDER_PULL_PHASE_STATUS_SUCCEEDED);
  REQUIRE(synced->push.status == HOLDER_PUSH_PHASE_STATUS_PUSHED);
  // A third device must recover the pushed edit from the remote, independently
  // of either writer's working tree or database.
  holder_context* opened = nullptr;
  const auto observer_dir = holder::test::make_temp_dir();
  const auto schema = schema_sql();
  REQUIRE(
      holder_context_open(observer_dir.string().c_str(), schema.c_str(), &opened, &f.error) ==
      HOLDER_OK
  );
  const std::unique_ptr<holder_context, decltype(&holder_context_destroy)> observer(
      opened,
      holder_context_destroy
  );
  holder_recovery_token_import_request request{"velvet badger lantern", f.token.c_str()};
  const holder_recovery_token_global_import_result* recovered = nullptr;
  REQUIRE(
      holder_import_recovery_token_global(
          observer.get(),
          &request,
          f.arena,
          &recovered,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(
      recovered->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED
  );
  REQUIRE(
      holder_get_card(observer.get(), f.project_id.c_str(), id.c_str(), f.arena, &card, &f.error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(card->content) == "Edited on the restored device");
}

TEST_CASE(
    "Generated encrypted history distinguishes a missing key from an unavailable revision",
    "[capi][history-key]"
) {
  Fixture f;
  const auto id = f.add_card();
  const holder_card_history_page* history = nullptr;
  const auto status = holder_list_card_history(
      f.source,
      f.project_id.c_str(),
      id.c_str(),
      nullptr,
      nullptr,
      f.arena,
      &history,
      &f.error
  );
  INFO((f.error ? holder_error_message(f.error) : "no error"));
  REQUIRE(status == HOLDER_OK);
  REQUIRE(history->entries.count > 0);
  // This old encrypted project has no manifest for authenticating the Identity cache.
  CHECK(history->entries.items[0].author.attribution == nullptr);
  const std::string revision = history->entries.items[0].last_oid;
  {
    holder::test::EnvGuard missing_key(
        "HOLDER_TEST_KEYSTORE_DIR",
        (f.data_dir / "empty-keystore").string()
    );
    const holder_card_history_snapshot* snapshot = nullptr;
    REQUIRE(
        holder_get_card_history_snapshot(
            f.source,
            f.project_id.c_str(),
            id.c_str(),
            revision.c_str(),
            f.arena,
            &snapshot,
            &f.error
        ) == HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE
    );
    REQUIRE(f.error != nullptr);
    REQUIRE(snapshot == nullptr);
    holder_error_destroy(f.error);
    f.error = nullptr;
  }
  // Restoring access to the key makes the same committed revision readable.
  const holder_card_history_snapshot* snapshot = nullptr;
  REQUIRE(
      holder_get_card_history_snapshot(
          f.source,
          f.project_id.c_str(),
          id.c_str(),
          revision.c_str(),
          f.arena,
          &snapshot,
          &f.error
      ) == HOLDER_OK
  );
  REQUIRE(snapshot->snapshot.exists);
  REQUIRE(std::string(snapshot->snapshot.body) == "hidden");
}

TEST_CASE(
    "A recovered project's first pull refuses a remote holding a different project",
    "[capi][privacy]"
) {
  Fixture f;
  REQUIRE(
      f.restore()->pull_status == HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED
  );
  const std::filesystem::path root =
      holder::project::ProjectRepo(f.target->db).get(f.project_id).value().root_path;
  SECTION("after a card was written while it waited") {
    holder_new_card request{};
    request.title = "Written here";
    request.content = "before the first pull";
    const holder_card* card = nullptr;
    REQUIRE(
        holder_create_card(f.target, f.project_id.c_str(), &request, f.arena, &card, &f.error) ==
        HOLDER_OK
    );
  }
  SECTION("with nothing written, so its branch has no commits") {}
  holder::git::GitRepo target_git;
  target_git.open_existing(root);
  const auto before = target_git.head_oid();

  const auto other = f.data_dir / "other-project";
  holder::git::GitRepo other_git;
  other_git.open_or_init(other);
  other_git.write_file(
      holder::project::kProjectBootstrapPath,
      R"({"version": 1, "project_id": "another-project", "mode": "plain"})"
  );
  other_git.stage_path(holder::project::kProjectBootstrapPath);
  other_git.commit("Another project");
  holder_project_update change{};
  const auto other_url = other.string();
  change.git_remote_url = {HOLDER_SET, other_url.c_str()};
  const holder_project* updated = nullptr;
  REQUIRE(
      holder_update_project(f.target, f.project_id.c_str(), &change, f.arena, &updated, &f.error) ==
      HOLDER_OK
  );

  const holder_sync_result* pulled = nullptr;
  REQUIRE(
      holder_pull_project(f.target, f.project_id.c_str(), f.arena, &pulled, &f.error) == HOLDER_OK
  );
  REQUIRE(pulled->pull.status == HOLDER_PULL_PHASE_STATUS_FAILED);
  REQUIRE(pulled->pull.error_message != nullptr);
  INFO(pulled->pull.error_message);
  CHECK(std::string(pulled->pull.error_message).find("different project") != std::string::npos);
  CHECK(target_git.head_oid() == before);
  CHECK(std::filesystem::exists(root / holder::project::kPendingRecoveryPath));
  CHECK_FALSE(std::filesystem::exists(root / holder::project::kProjectBootstrapPath));
}
