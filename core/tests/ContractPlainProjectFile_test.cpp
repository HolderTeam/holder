// A plain project's file: it names the project and its remote, with no key and no PIN, so another
// device with access to the remote can add the project.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"

#include <git2.h>

#include <filesystem>
#include <optional>
#include <string>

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
};

std::string bare_remote(const std::filesystem::path& dir) {
  const auto path = dir / "remote.git";
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, path.string().c_str(), 1) == 0);
  git_repository_free(repo);
  return path.string();
}

contract::Project make(
    Host& host,
    contract::NewProjectPrivacyMode mode,
    const std::optional<std::string>& remote
) {
  contract::NewProject request;
  request.name = "Family";
  request.privacy_mode = mode;
  const auto made = contract::create_project(host.context, request);
  if (remote) {
    contract::ProjectUpdate update;
    update.git_remote_url = std::optional<std::string>(*remote);
    contract::update_project(host.context, made.project_id, update);
  }
  return made;
}

contract::RecoveryTokenImportRequest import_request(
    const std::string& token,
    std::string pin = ""
) {
  contract::RecoveryTokenImportRequest request;
  request.pin = std::move(pin);
  request.recovery_token = token;
  return request;
}

} // namespace

TEST_CASE("A plain project's file brings the project to another device", "[contract][recovery]") {
  Host owner;
  const auto remote = bare_remote(owner.dir);
  const auto project = make(owner, contract::NewProjectPrivacyMode::Plain, remote);
  contract::NewCard card;
  card.title = "Shopping";
  card.content = "milk";
  const auto made = contract::create_card(owner.context, project.project_id, card);
  REQUIRE(
      contract::push_project(owner.context, project.project_id, contract::PushOptions{}).status ==
      contract::SyncResultStatus::Succeeded
  );

  // No PIN: nothing in it is secret.
  const auto exported =
      contract::export_project_recovery_token(owner.context, project.project_id, {""});
  CHECK(exported.key_id.empty());
  CHECK(exported.recovery_token.find(remote) != std::string::npos);

  Host other;
  const auto imported = contract::import_recovery_token_global(
      other.context,
      import_request(exported.recovery_token)
  );
  CHECK(imported.project_id == project.project_id);
  CHECK(imported.project_created);
  CHECK(imported.remote_configured);
  REQUIRE(imported.pull_status == contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded);
  const auto there = contract::get_project(other.context, project.project_id);
  CHECK(there.name == "Family");
  CHECK(there.privacy_mode == contract::ProjectPrivacyMode::Plain);
  CHECK(there.git_remote_url == remote);
  CHECK(contract::get_card(other.context, project.project_id, made.card_id).content == "milk");

  // Importing it again finds the project rather than making another.
  const auto again = contract::import_recovery_token_global(
      other.context,
      import_request(exported.recovery_token, "any")
  );
  CHECK_FALSE(again.project_created);
}

TEST_CASE("A plain project without a remote has nothing to share", "[contract][recovery]") {
  Host owner;
  const auto project = make(owner, contract::NewProjectPrivacyMode::Plain, std::nullopt);
  CHECK_THROWS_AS(
      contract::export_project_recovery_token(owner.context, project.project_id, {""}),
      contract::InvalidArgument
  );
}

TEST_CASE("An encrypted project's file still needs a PIN", "[contract][recovery]") {
  Host owner;
  const auto project = make(owner, contract::NewProjectPrivacyMode::EncryptedGit, std::nullopt);
  CHECK_THROWS_AS(
      contract::export_project_recovery_token(owner.context, project.project_id, {""}),
      contract::InvalidArgument
  );
  const auto exported =
      contract::export_project_recovery_token(owner.context, project.project_id, {"1234"});
  CHECK_FALSE(exported.key_id.empty());

  Host other;
  CHECK_THROWS_AS(
      contract::import_recovery_token_global(
          other.context,
          import_request(exported.recovery_token)
      ),
      contract::RecoveryTokenInvalid
  );
}

TEST_CASE("A plain project's file is refused where it can't apply", "[contract][recovery]") {
  Host owner;
  const auto remote = bare_remote(owner.dir);
  const auto plain = make(owner, contract::NewProjectPrivacyMode::Plain, remote);
  const auto token =
      contract::export_project_recovery_token(owner.context, plain.project_id, {""}).recovery_token;

  // It holds no key, so it can't restore one.
  CHECK_THROWS_AS(
      contract::import_project_recovery_token(
          owner.context,
          plain.project_id,
          import_request(token, "1234")
      ),
      contract::RecoveryTokenInvalid
  );

  // A damaged one is invalid, not taken for an encrypted project's.
  CHECK_THROWS_AS(
      contract::import_recovery_token_global(
          owner.context,
          import_request(R"({"version":1,"plain_project":{"project_id":""}})")
      ),
      contract::RecoveryTokenInvalid
  );
}
