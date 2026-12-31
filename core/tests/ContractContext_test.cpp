// The contract's operations on a context a host makes from its own services, as a daemon worker
// does, and core's failures as the contract's error kinds.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "api/CoreErrors.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "model/ConflictError.h"
#include "privacy/PrivacyError.h"
#include "project/ProjectRepo.h"

#include <holder/holder_api.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace {

// The host's Git, which counts the commits made through it.
class CountingGit final : public holder::git::GitOps {
 public:
  holder::git::RealGitOps real;
  int commits = 0;
  void open_or_init(const std::filesystem::path& p) override { real.open_or_init(p); }
  void write_file(const std::filesystem::path& p, const std::string& bytes) override {
    real.write_file(p, bytes);
  }
  void stage_path(const std::filesystem::path& p) override { real.stage_path(p); }
  void remove_path(const std::filesystem::path& p) override { real.remove_path(p); }
  void commit(const std::string& message) override {
    real.commit(message);
    ++commits;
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
  std::filesystem::path repo_dir() const override { return real.repo_dir(); }
};

template <class Kind> void translated_as(holder::privacy::PrivacyErrorCode code) {
  const auto raise_privacy_error = [&]() -> int {
    throw holder::privacy::PrivacyError(code, "privacy");
  };
  REQUIRE_THROWS_AS(holder::contract::with_contract_errors(raise_privacy_error), Kind);
}

} // namespace

TEST_CASE(
    "Direct contract inputs reject unsupported enum choices before accessing storage",
    "[contract][broad-contract-validation]"
) {
  holder_context context;
  const auto invalid_scope = static_cast<holder::contract::CardReferenceResolveRequestScope>(-1);
  holder::contract::CardReferenceResolveRequest reference{
      "unopened-project",
      "card",
      invalid_scope
  };
  REQUIRE_THROWS_AS(
      holder::contract::resolve_card_reference(context, reference),
      holder::contract::InvalidArgument
  );
  holder::contract::NewStorageLocation location;
  location.project_id = "unopened-project";
  location.name = "Invalid provider";
  location.provider = static_cast<holder::contract::NewStorageLocationProvider>(-1);
  REQUIRE_THROWS_AS(
      holder::contract::create_storage_location(context, location),
      holder::contract::InvalidArgument
  );
  REQUIRE_THROWS_AS(
      holder::contract::register_storage_provider(
          static_cast<holder::contract::RegisterStorageProviderKind>(-1),
          nullptr
      ),
      std::invalid_argument
  );
}

TEST_CASE(
    "An unsupported direct move intent cannot silently move a card up a level",
    "[contract][invalid-move-intent]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts(db);
  CountingGit git;
  holder_context context(db, fts, &git);
  context.projects_root = dir / "projects";
  holder::contract::NewProject request;
  request.name = "Move validation";
  request.privacy_mode = holder::contract::NewProjectPrivacyMode::Plain;
  const auto project = holder::contract::create_project(context, request);
  holder::contract::NewCard card;
  card.title = "Parent";
  const auto parent = holder::contract::create_card(context, project.project_id, card);
  card.title = "Child";
  card.parent_card_id = parent.card_id;
  const auto child = holder::contract::create_card(context, project.project_id, card);
  const auto commits = git.commits;
  holder::contract::CardMove move;
  move.intent = static_cast<holder::contract::CardMoveIntent>(-1);
  REQUIRE_THROWS_AS(
      holder::contract::move_card(context, project.project_id, child.card_id, move),
      holder::contract::InvalidArgument
  );
  const auto current = holder::contract::get_card(context, project.project_id, child.card_id);
  CHECK(current.parent_card_id == parent.card_id);
  CHECK(current.sort_key == child.sort_key);
  CHECK(current.updated_at == child.updated_at);
  CHECK(git.commits == commits);
  move.intent = holder::contract::CardMoveIntent::UpLevel;
  const auto moved = holder::contract::move_card(context, project.project_id, child.card_id, move);
  CHECK_FALSE(moved.parent_card_id.has_value());
  CHECK(git.commits == commits + 1);
}

TEST_CASE("The contract's operations run on a host's database, indexer and Git", "[contract]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  CountingGit git;
  holder::model::Project project;
  project.project_id = "project-host";
  project.name = "Host";
  project.root_path = (dir / "repo").string();
  project.privacy_mode = "plain";
  project.created_at = project.updated_at = 1;
  holder::project::ProjectRepo(db).create(project);

  holder_context context(db, fts, &git);
  holder::contract::NewCard request;
  request.title = "Hosted";
  request.content = "Body #draft";
  const auto card = holder::contract::create_card(context, project.project_id, request);
  REQUIRE(git.commits == 1);
  REQUIRE(
      holder::contract::get_card(context, project.project_id, card.card_id).content == "Body #draft"
  );
  REQUIRE(holder::card::CardRepo(db).get(card.card_id).has_value());
  const auto page = holder::contract::list_cards(
      context,
      project.project_id,
      std::nullopt,
      std::string("draft"),
      holder::contract::ListCardsOrder::CardIdAsc,
      10,
      std::nullopt,
      false,
      false,
      std::nullopt
  );
  REQUIRE(page.items.size() == 1);
}

TEST_CASE("Core's failures become the contract's error kinds", "[contract]") {
  using holder::privacy::PrivacyErrorCode;
  translated_as<holder::contract::KeyringUnavailable>(PrivacyErrorCode::KeyringUnavailable);
  translated_as<holder::contract::KeyMissing>(PrivacyErrorCode::KeyMaterialMissing);
  translated_as<holder::contract::DataCorrupted>(PrivacyErrorCode::EnvelopeInvalid);
  translated_as<holder::contract::DataCorrupted>(PrivacyErrorCode::EnvelopeMetadataMismatch);
  translated_as<holder::contract::DataCorrupted>(PrivacyErrorCode::CryptMetadataMissing);
  translated_as<holder::contract::DataCorrupted>(PrivacyErrorCode::EncryptionSafetyCheckFailed);
  CHECK_THROWS_AS(
      holder::contract::with_contract_errors([] {
        throw holder::model::CardFileError("cards/a.md", "the YAML at the top can't be read");
      }),
      holder::contract::DataCorrupted
  );
  // Failures the contract does not name stay unexpected.
  translated_as<holder::privacy::PrivacyError>(PrivacyErrorCode::PrivacyCryptoFailed);
  translated_as<holder::privacy::PrivacyError>(PrivacyErrorCode::RecoveryTokenInvalid);
  // Keep lambda types outside Catch's expression decomposition: its compile-time
  // checks otherwise instantiate extra, uncalled copies of this header template.
  const auto raise_conflict = []() -> int {
    throw holder::model::ConflictError("card_id already exists");
  };
  REQUIRE_THROWS_AS(
      holder::contract::with_contract_errors(raise_conflict),
      holder::contract::Conflict
  );
  const auto answer = [] {
    return 7;
  };
  REQUIRE(holder::contract::with_contract_errors(answer) == 7);
}

TEST_CASE(
    "The C API reports an encrypted project's missing key as HOLDER_ERROR_KEY_MISSING",
    "[capi][contract]"
) {
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string());
  std::ifstream schema_file(SCHEMA_SQL_PATH);
  const std::string schema(
      (std::istreambuf_iterator<char>(schema_file)),
      std::istreambuf_iterator<char>()
  );
  holder_context* context = nullptr;
  holder_error* error = nullptr;
  holder_arena* arena = holder_arena_new();
  REQUIRE(
      holder_context_open((dir / "data").string().c_str(), schema.c_str(), &context, &error) ==
      HOLDER_OK
  );
  holder_new_project project_request{};
  project_request.name = "Secret";
  project_request.privacy_mode = HOLDER_NEW_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT;
  const holder_project* project = nullptr;
  REQUIRE(holder_create_project(context, &project_request, arena, &project, &error) == HOLDER_OK);
  const std::string project_id = project->project_id;
  holder_new_card request{};
  request.title = "Sealed";
  request.content = "Secret body";
  const holder_card* card = nullptr;
  REQUIRE(
      holder_create_card(context, project_id.c_str(), &request, arena, &card, &error) == HOLDER_OK
  );
  const std::string card_id = card->card_id;

  {
    holder::test::EnvGuard elsewhere("HOLDER_TEST_KEYSTORE_DIR", (dir / "empty-keystore").string());
    REQUIRE(
        holder_get_card(context, project_id.c_str(), card_id.c_str(), arena, &card, &error) ==
        HOLDER_ERROR_KEY_MISSING
    );
    holder_error_destroy(error);
    error = nullptr;
    const holder_card_list_item_page* page = nullptr;
    REQUIRE(
        holder_list_cards(
            context,
            project_id.c_str(),
            {},
            nullptr,
            HOLDER_LIST_CARDS_ORDER_DEFAULT,
            nullptr,
            nullptr,
            true,
            false,
            HOLDER_LIST_CARDS_CARD_TYPE_NONE,
            arena,
            &page,
            &error
        ) == HOLDER_ERROR_KEY_MISSING
    );
    holder_error_destroy(error);
    error = nullptr;
    REQUIRE(
        holder_list_cards(
            context,
            project_id.c_str(),
            {},
            nullptr,
            HOLDER_LIST_CARDS_ORDER_DEFAULT,
            nullptr,
            nullptr,
            false,
            false,
            HOLDER_LIST_CARDS_CARD_TYPE_NONE,
            arena,
            &page,
            &error
        ) == HOLDER_OK
    );
    REQUIRE(
        holder_create_card(context, project_id.c_str(), &request, arena, &card, &error) ==
        HOLDER_ERROR_KEY_MISSING
    );
    holder_error_destroy(error);
    error = nullptr;
    // A link whose card cannot be written is not made: the index changes with the file or not at
    // all.
    holder_new_link link{};
    link.target_type = HOLDER_NEW_LINK_TARGET_TYPE_CARD;
    link.target_id = card_id.c_str();
    const holder_link* made = nullptr;
    REQUIRE(
        holder_add_card_link(
            context,
            project_id.c_str(),
            card_id.c_str(),
            &link,
            arena,
            &made,
            &error
        ) == HOLDER_ERROR_KEY_MISSING
    );
    holder_error_destroy(error);
    error = nullptr;
  }
  const holder_link_list* links = nullptr;
  REQUIRE(
      holder_list_card_links(
          context,
          project_id.c_str(),
          card_id.c_str(),
          true,
          arena,
          &links,
          &error
      ) == HOLDER_OK
  );
  REQUIRE(links->count == 0);
  REQUIRE(
      holder_get_card(context, project_id.c_str(), card_id.c_str(), arena, &card, &error) ==
      HOLDER_OK
  );
  REQUIRE(std::string(card->content) == "Secret body");
  holder_arena_free(arena);
  holder_context_destroy(context);
}

TEST_CASE(
    "holder_arena_alloc gives zeroed, aligned memory that lives with the arena",
    "[contract]"
) {
  CHECK(holder_arena_alloc(nullptr, 8) == nullptr);
  holder_arena* arena = holder_arena_new();
  REQUIRE(arena);
  CHECK(holder_arena_alloc(arena, SIZE_MAX) == nullptr);
  CHECK(holder_arena_alloc(arena, 0) != nullptr);
  auto* bytes = static_cast<unsigned char*>(holder_arena_alloc(arena, 100));
  REQUIRE(bytes);
  CHECK(reinterpret_cast<std::uintptr_t>(bytes) % alignof(std::max_align_t) == 0);
  CHECK(std::all_of(bytes, bytes + 100, [](unsigned char byte) {
    return byte == 0;
  }));
  holder_arena_free(arena);
}
