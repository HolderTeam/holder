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
#include "message/HolderMessage.h"
#include "project/ProjectRegistry.h"

#include <git2.h>

#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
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

// The real thing, with something to run in the middle of the download.
class GitDuringFetch final : public holder::git::GitOps {
 public:
  using Path = std::filesystem::path;
  using Merge = holder::git::GitRepo::DivergedMergeResult;
  using Text = std::string;
  std::function<void()> during_fetch;

  void fetch_remote(const Text& name) override {
    during_fetch();
    real_.fetch_remote(name);
  }
  void fetch_remote_from(const Text& name, const Text& url) override {
    during_fetch();
    real_.fetch_remote_from(name, url);
  }
  void open_or_init(const Path& path) override { real_.open_or_init(path); }
  void write_file(const Path& path, const Text& text) override { real_.write_file(path, text); }
  void stage_path(const Path& path) override { real_.stage_path(path); }
  void remove_path(const Path& path) override { real_.remove_path(path); }
  void commit(const Text& message) override { real_.commit(message); }
  void set_remote(const Text& name, const Text& url) override { real_.set_remote(name, url); }
  void remove_remote(const Text& name) override { real_.remove_remote(name); }
  void pull_remote_ff_only(const Text& name) override { real_.pull_remote_ff_only(name); }
  void pull_fetched_ff_only(const Text& name) override { real_.pull_fetched_ff_only(name); }
  std::optional<Text> effective_remote_url(const Text& name) override {
    return real_.effective_remote_url(name);
  }
  std::optional<Text> fetched_remote_oid_hex(const Text& name) override {
    return real_.fetched_remote_oid_hex(name);
  }
  holder::git::RemoteProbeResult probe_remote(const Text& name) override {
    return real_.probe_remote(name);
  }
  holder::git::PushResult push_branch(const Text& name, const Text& branch, bool upstream)
      override {
    return real_.push_branch(name, branch, upstream);
  }
  Merge merge_remote_taking_theirs_for_conflicts(const Text& name, const Text& a, const Text& b)
      override {
    return real_.merge_remote_taking_theirs_for_conflicts(name, a, b);
  }
  Merge merge_unrelated_remote_taking_theirs(const Text& name, const Text& a, const Text& b)
      override {
    return real_.merge_unrelated_remote_taking_theirs(name, a, b);
  }
  std::optional<Text> read_blob_at(const Text& commit, const Path& path) override {
    return real_.read_blob_at(commit, path);
  }
  std::optional<Text> read_blob(const Text& oid) override { return real_.read_blob(oid); }
  Path repo_dir() const override { return real_.repo_dir(); }

 private:
  holder::git::RealGitOps real_;
};

struct SharedProject {
  Host owner;
  std::string remote = bare_remote(owner.dir);
  std::string project_id;
  std::string card_id;
  std::string file;

  SharedProject() {
    project_id = make(owner, contract::NewProjectPrivacyMode::Plain, remote).project_id;
    contract::NewCard card;
    card.title = "Shopping";
    card.content = "milk";
    card_id = contract::create_card(owner.context, project_id, card).card_id;
    contract::push_project(owner.context, project_id, contract::PushOptions{});
    file = contract::export_project_recovery_token(owner.context, project_id, {""}).recovery_token;
  }
};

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
  // The remote travels in it: checked below, where the other device syncs with it. (A Windows
  // path's backslashes are escaped in the file, so it isn't searched for here.)
  CHECK(exported.recovery_token.find("plain_project") != std::string::npos);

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

TEST_CASE("A card can be saved while a project's file downloads the rest", "[contract][recovery]") {
  SharedProject shared;
  Host other;
  GitDuringFetch git;
  other.context.git = &git;
  std::string saved;
  bool finished = false;
  std::future<void> saving;
  git.during_fetch = [&] {
    // Another worker, with its own Git connection and database connection.
    saving = std::async(std::launch::async, [&] {
      holder::platform::Db db;
      db.open(other.dir / "holder.db");
      holder::index::FtsIndexer fts(db);
      holder::git::RealGitOps own;
      holder_context context{db, fts, &own};
      contract::NewCard card;
      card.title = "Mine";
      card.content = "eggs";
      saved = contract::create_card(context, shared.project_id, card).card_id;
    });
    finished = saving.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  };

  const auto imported =
      contract::import_recovery_token_global(other.context, import_request(shared.file));
  REQUIRE(saving.valid());
  saving.get();
  CHECK(finished);
  CHECK(imported.pull_error == std::nullopt);
  CHECK(imported.pull_status == contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded);
  // Both the card saved meanwhile and the downloaded one are there.
  CHECK(contract::get_card(other.context, shared.project_id, saved).content == "eggs");
  CHECK(contract::get_card(other.context, shared.project_id, shared.card_id).content == "milk");
}

TEST_CASE("A project removed during its file's download stays removed", "[contract][recovery]") {
  SharedProject shared;
  Host other;
  GitDuringFetch git;
  other.context.git = &git;
  git.during_fetch = [&] {
    contract::delete_project(other.context, shared.project_id);
  };
  CHECK_THROWS_AS(
      contract::import_recovery_token_global(other.context, import_request(shared.file)),
      contract::NotFound
  );
  const auto roots = holder::core::ProjectRegistry(other.context.registry_path).roots();
  CHECK(roots.empty());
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
  const auto exported = contract::export_project_recovery_token(
      owner.context,
      project.project_id,
      {"velvet badger lantern"}
  );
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

TEST_CASE("A new file needs a password of 12 characters", "[contract][recovery]") {
  Host owner;
  const auto project = make(owner, contract::NewProjectPrivacyMode::EncryptedGit, std::nullopt);
  const auto save = [&](std::string typed) {
    return contract::export_project_recovery_token(owner.context, project.project_id, {typed});
  };
  // Spaces and invisible characters don't make it longer, and an accent isn't two characters.
  for (const std::string typed :
       {"elevenchars", "a b c d e f g h i j k", "elevenchars\u200b", "\u00e9levenchars", "\xff"})
    CHECK_THROWS_AS(save(typed), contract::InvalidArgument);
  CHECK_NOTHROW(save("twelve chars!"));
}

TEST_CASE("A file from another version of Holder says so", "[contract][recovery]") {
  Host owner;
  const auto project = make(owner, contract::NewProjectPrivacyMode::EncryptedGit, std::nullopt);
  const auto exported = contract::export_project_recovery_token(
      owner.context,
      project.project_id,
      {"velvet badger lantern"}
  );
  const auto said = [&](int version) {
    auto message = holder::message::read(exported.recovery_token);
    message.payload["version"] = version;
    const auto request =
        import_request(holder::message::write(std::move(message)), "velvet badger lantern");
    try {
      contract::import_recovery_token_global(owner.context, request);
    } catch (const contract::RecoveryTokenFromAnotherVersion& error) {
      return std::string(error.what());
    }
    return std::string("opened");
  };
  CHECK(said(1).find("older Holder") != std::string::npos);
  CHECK(said(2) == "opened");
  CHECK(said(3).find("newer Holder") != std::string::npos);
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
          import_request(token, "velvet badger lantern")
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

TEST_CASE(
    "Opening a project's file keeps the remote this device already has",
    "[contract][recovery]"
) {
  Host owner;
  const auto remote = bare_remote(owner.dir);
  const auto project = make(owner, contract::NewProjectPrivacyMode::Plain, remote);
  REQUIRE(
      contract::push_project(owner.context, project.project_id, contract::PushOptions{}).status ==
      contract::SyncResultStatus::Succeeded
  );
  const auto old_file =
      contract::export_project_recovery_token(owner.context, project.project_id, {""})
          .recovery_token;

  Host other;
  contract::import_recovery_token_global(other.context, import_request(old_file));
  // The repository moved, and this device was told.
  const auto moved = (other.dir / "moved.git").string();
  contract::ProjectUpdate update;
  update.git_remote_url = std::optional<std::string>(moved);
  contract::update_project(other.context, project.project_id, update);

  // An old file opened later doesn't send syncing back.
  const auto again =
      contract::import_recovery_token_global(other.context, import_request(old_file));
  CHECK(again.remote_hint_present);
  CHECK(contract::get_project(other.context, project.project_id).git_remote_url == moved);
}

TEST_CASE("A project's file never carries a password from its remote", "[contract][recovery]") {
  Host owner;
  const auto plain = make(
      owner,
      contract::NewProjectPrivacyMode::Plain,
      std::string("https://alice:ghp_secret@github.com/alice/family.git")
  );
  const auto file =
      contract::export_project_recovery_token(owner.context, plain.project_id, {""}).recovery_token;
  CHECK(file.find("ghp_secret") == std::string::npos);
  CHECK(file.find("alice:") == std::string::npos);
  CHECK(file.find("https://github.com/alice/family.git") != std::string::npos);

  // Whatever the scheme's case.
  const auto shouting = make(
      owner,
      contract::NewProjectPrivacyMode::Plain,
      std::string("HTTPS://alice:ghp_secret@github.com/alice/family.git")
  );
  CHECK(
      contract::export_project_recovery_token(owner.context, shouting.project_id, {""})
          .recovery_token.find("ghp_secret") == std::string::npos
  );

  // A token alone as the user goes too; an SSH remote's user stays.
  const auto token_only = make(
      owner,
      contract::NewProjectPrivacyMode::Plain,
      std::string("https://ghp_secret@github.com/alice/family.git")
  );
  CHECK(
      contract::export_project_recovery_token(owner.context, token_only.project_id, {""})
          .recovery_token.find("ghp_secret") == std::string::npos
  );
  const auto ssh = make(
      owner,
      contract::NewProjectPrivacyMode::Plain,
      std::string("git@github.com:alice/family.git")
  );
  CHECK(
      contract::export_project_recovery_token(owner.context, ssh.project_id, {""})
          .recovery_token.find("git@github.com:alice/family.git") != std::string::npos
  );
}
