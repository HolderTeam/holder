#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectStore.h"
#include "project/ProjectSyncRepo.h"
#include "resource/LocationStore.h"
#include "resource/ResourceStore.h"
#include "sync/ProjectSyncOperation.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr const char* kResourceId = "11111111-1111-4111-8111-111111111111";
constexpr const char* kLocationId = "22222222-2222-4222-8222-222222222222";
constexpr const char* kThreadId = "33333333-3333-4333-8333-333333333333";
constexpr const char* kMessageId = "44444444-4444-4444-8444-444444444444";
constexpr const char* kSecondMessageId = "55555555-5555-4555-8555-555555555555";

// One device's copy of the project.
struct Device {
  explicit Device(const std::filesystem::path& dir, const std::string& name)
      : root(dir / name),
        db(holder::test::open_db_with_schema(dir / (name + ".db"))),
        fts(db) {}

  holder::model::Project project() { return holder::project::ProjectRepo(db).list().at(0); }

  // As the app does it: the database row, then the files.
  void rename(const std::string& name, long long now) {
    holder::project::ProjectRepo(db).update_name(project().project_id, name, now);
    holder::project::write_project_manifest(git, project());
    git.commit("Update project metadata");
  }

  void set_provider(const std::string& provider, long long now) {
    holder::project::ProjectRepo(db).update_git_provider(project().project_id, provider, now);
    holder::project::write_project_manifest(git, project());
    git.commit("Update project metadata");
  }

  holder::sync::ProjectSyncResult pull(long long now) {
    return holder::sync::run_project_sync(
        db,
        &fts,
        git,
        project().project_id,
        {.pull = true, .push = false, .branch = "", .now = now}
    );
  }

  void put_resource(const std::string& label, const std::string& creator, long long now) {
    holder::model::ResourceBundle bundle;
    bundle.resource =
        {kResourceId, project().project_id, type, label, {{"creator", {creator}}}, 1, now};
    bundle.assets = assets;
    holder::resource::ResourceStore(db, nullptr, &git).put(bundle);
  }

  std::optional<holder::model::ResourceBundle> resource() {
    return holder::resource::ResourceStore(db, nullptr, &git).get(kResourceId);
  }

  void put_location(const std::string& name, long long now) {
    holder::resource::LocationStore(db, nullptr, &git)
        .put({kLocationId, project().project_id, name, "local", {}, 1, now});
  }

  // A file kept in the location.
  void use_location() {
    const std::string hash(64, 'a');
    assets = {
        {"asset",
         kResourceId,
         "photo.jpg",
         "image/jpeg",
         1,
         hash,
         1,
         1,
         {{"placement", "asset", kLocationId, "key", "raw", 1, hash, 1}}}
    };
    put_resource("Photo", "A", 2);
  }

  void put_thread(const std::string& title, long long now) {
    holder::model::AiThread thread;
    thread.thread_id = kThreadId;
    thread.project_id = project().project_id;
    thread.title = title;
    thread.created_at = 1;
    thread.updated_at = now;
    holder::ai::AiThreadRepo threads(db);
    if (!threads.get(kThreadId)) threads.create(thread);
    holder::ai::write_ai_thread_manifest(git, project(), thread);
    git.commit("Save AI thread");
  }

  void remove_file(const std::string& path) {
    std::filesystem::remove(root / path);
    git.remove_path(path);
    git.commit("Remove " + path);
  }

  static holder::model::AiMessage message(const std::string& id, const std::string& text) {
    holder::model::AiMessage out;
    out.message_id = id;
    out.thread_id = kThreadId;
    out.role = "user";
    out.source = "manual_paste";
    out.content = text;
    out.created_at = 1;
    return out;
  }

  holder::ai::AiMessageRepo messages() { return {db, &fts, nullptr, &git}; }

  std::filesystem::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts;
  holder::git::RealGitOps git;
  std::string type = "book";
  std::vector<holder::model::Asset> assets;
};

// Two devices with the same project; "here" pulls from "there".
struct TwoDevices {
  explicit TwoDevices(bool encrypted = false)
      : dir(holder::test::make_temp_dir()),
        keystore(
            (std::filesystem::create_directories(dir / "keys"), "HOLDER_TEST_KEYSTORE_DIR"),
            (dir / "keys").string()
        ),
        there(dir, "there"),
        here(dir, "here") {
    holder::model::Project project;
    project.name = "Groceries";
    project.root_path = there.root.string();
    project.privacy_mode = encrypted ? "encrypted_git" : "plain";
    project.created_at = project.updated_at = 1;
    holder::project::ProjectStore(there.db, &there.git)
        .create(project, holder::identity::uuid_v4, std::nullopt);
  }

  // Everything there so far, here too.
  void share() {
    if (holder::project::ProjectRepo(here.db).list().empty()) {
      auto project = there.project();
      project.root_path = here.root.string();
      project.git_remote_url = there.root.string();
      holder::project::ProjectRepo(here.db).create(project);
    }
    const auto result = here.pull(2);
    INFO(result.pull.error_message.value_or(""));
    REQUIRE(result.succeeded());
  }

  std::filesystem::path dir;
  holder::test::EnvGuard keystore;
  Device there;
  Device here;
};

} // namespace

TEST_CASE("A pulled project name reaches the database", "[sync][project-files]") {
  TwoDevices devices(GENERATE(false, true));
  devices.share();
  const auto address = devices.here.project().git_remote_url;
  devices.there.rename("Shopping", 5);
  REQUIRE(devices.here.pull(6).succeeded());
  CHECK(devices.here.project().name == "Shopping");
  CHECK(devices.here.project().updated_at == 5);
  // The address belongs to this device.
  CHECK(devices.here.project().git_remote_url == address);

  // Saving another setting used to write the old name back over the new one.
  devices.here.set_provider("github", 7);
  CHECK(holder::project::read_project_manifest(devices.here.root).name == "Shopping");
}

TEST_CASE("Pulled settings that can't be used leave the project alone", "[sync][project-files]") {
  TwoDevices devices;
  devices.share();
  const auto manifest = holder::project::kProjectManifestPath;
  SECTION("damaged") { devices.there.git.write_file(manifest, "{"); }
  SECTION("another project's") {
    auto other = devices.there.project();
    other.project_id = "another";
    other.name = "Other";
    devices.there.git.write_file(manifest, holder::project::render_project_manifest(other));
    devices.there.git.write_file(
        holder::project::kProjectBootstrapPath,
        holder::project::render_project_bootstrap(other)
    );
    devices.there.git.stage_path(holder::project::kProjectBootstrapPath);
  }
  devices.there.git.stage_path(manifest);
  devices.there.git.commit("Change the settings");
  CHECK(devices.here.pull(6).succeeded());
  CHECK(devices.here.project().name == "Groceries");
}

TEST_CASE("Different settings changed on two devices are both kept", "[sync][project-files]") {
  TwoDevices devices(GENERATE(false, true));
  devices.share();
  devices.there.rename("Shopping", 5);
  devices.here.set_provider("github", 6);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(result.pull.changes.clashes.empty());
  CHECK(devices.here.project().name == "Shopping");
  CHECK(devices.here.project().git_provider == "github");
  const auto saved = holder::project::read_project_manifest(devices.here.root);
  CHECK(saved.name == "Shopping");
  CHECK(saved.git_provider == "github");
}

TEST_CASE("A project renamed on both devices reports the name not kept", "[sync][project-files]") {
  TwoDevices devices(GENERATE(false, true));
  devices.share();
  devices.there.rename("Shopping", 5);
  devices.here.rename("Food", 6);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(devices.here.project().name == "Shopping");
  REQUIRE(result.pull.changes.clashes.size() == 1);
  const auto& clash = result.pull.changes.clashes[0];
  CHECK(clash.kind == "project_settings");
  CHECK(clash.label == "Shopping");
  CHECK(clash.field == "name");
  CHECK_FALSE(clash.kept_this_device);
  CHECK(clash.dropped_text == "Food");
  // Kept with the project, for a pull that finishes in the background.
  const auto state =
      holder::project::ProjectSyncRepo(devices.here.db).get(devices.here.project().project_id);
  REQUIRE(state->last_pull_changes);
  CHECK(state->last_pull_changes->changes.clashes.size() == 1);
}

TEST_CASE("An older Holder's address for the remote is no clash", "[sync][project-files]") {
  TwoDevices devices;
  devices.share();
  const auto manifest = holder::project::kProjectManifestPath;
  auto body = nlohmann::json::parse(holder::project::render_project_manifest(devices.there.project()
  ));
  body["git_remote_url"] = "git@example.com:theirs.git";
  devices.there.git.write_file(manifest, body.dump(2));
  devices.there.git.stage_path(manifest);
  devices.there.git.commit("Update project metadata");
  const auto address = devices.here.project().git_remote_url;
  devices.here.rename("Food", 6);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(result.pull.changes.clashes.empty());
  CHECK(devices.here.project().name == "Food");
  CHECK(devices.here.project().git_remote_url == address);
}

TEST_CASE("Resource changes on two devices are combined", "[sync][project-files]") {
  TwoDevices devices(GENERATE(false, true));
  devices.there.put_resource("Book", "A", 2);
  devices.share();
  SECTION("different fields") {
    devices.there.put_resource("Better title", "A", 5);
    devices.here.put_resource("Book", "B", 6);
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    CHECK(result.pull.changes.clashes.empty());
    CHECK(devices.here.resource()->resource.label == "Better title");
    CHECK(devices.here.resource()->resource.metadata.at("creator").at(0) == "B");
  }
  SECTION("the same field") {
    devices.there.put_resource("Theirs", "A", 5);
    devices.here.put_resource("Ours", "A", 6);
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    CHECK(devices.here.resource()->resource.label == "Theirs");
    REQUIRE(result.pull.changes.clashes.size() == 1);
    CHECK(result.pull.changes.clashes[0].kind == "resource");
    CHECK(result.pull.changes.clashes[0].field == "resource.label");
    CHECK(result.pull.changes.clashes[0].dropped_text == "Ours");
  }
  SECTION("the same change") {
    devices.there.put_resource("Same", "A", 5);
    devices.here.put_resource("Same", "A", 6);
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    CHECK(result.pull.changes.empty());
  }
  SECTION("removed there, edited here") {
    holder::resource::ResourceStore(devices.there.db, nullptr, &devices.there.git)
        .remove(kResourceId);
    devices.here.put_resource("Ours", "A", 6);
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    REQUIRE(devices.here.resource());
    CHECK(devices.here.resource()->resource.label == "Ours");
    REQUIRE(result.pull.changes.clashes.size() == 1);
    CHECK(result.pull.changes.clashes[0].kept_this_device);
    CHECK_FALSE(result.pull.changes.clashes[0].field);
  }
  SECTION("edited there, removed here") {
    devices.there.put_resource("Theirs", "A", 5);
    holder::resource::ResourceStore(devices.here.db, nullptr, &devices.here.git)
        .remove(kResourceId);
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    REQUIRE(devices.here.resource());
    REQUIRE(result.pull.changes.clashes.size() == 1);
    CHECK_FALSE(result.pull.changes.clashes[0].kept_this_device);
  }
}

TEST_CASE("Text saved for a document is never made of two halves", "[sync][project-files]") {
  TwoDevices devices;
  devices.there.type = devices.here.type = "extraction";
  devices.there.put_resource("Text", "A", 2);
  devices.share();
  devices.there.put_resource("Theirs", "A", 5);
  devices.here.put_resource("Text", "B", 6);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(devices.here.resource()->resource.label == "Theirs");
  CHECK(devices.here.resource()->resource.metadata.at("creator").at(0) == "A");
  REQUIRE(result.pull.changes.clashes.size() == 1);
  CHECK_FALSE(result.pull.changes.clashes[0].field);
}

TEST_CASE("A location one device removed stays while the other uses it", "[sync][project-files]") {
  TwoDevices devices(GENERATE(false, true));
  devices.there.put_location("Photos", 2);
  devices.share();
  const bool removed_here = GENERATE(false, true);
  auto& removes = removed_here ? devices.here : devices.there;
  auto& uses = removed_here ? devices.there : devices.here;
  holder::resource::LocationStore(removes.db, nullptr, &removes.git).remove(kLocationId);
  uses.use_location();
  // Without the location the project can't be indexed, so this and every later pull failed.
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(holder::resource::LocationStore(devices.here.db, nullptr, &devices.here.git)
            .get(kLocationId)
            .has_value());
  REQUIRE(result.pull.changes.clashes.size() == 1);
  CHECK(result.pull.changes.clashes[0].kind == "location");
  CHECK(result.pull.changes.clashes[0].label == "Photos");
  CHECK(result.pull.changes.clashes[0].kept_this_device != removed_here);
}

TEST_CASE("An unused location one device removed stays removed", "[sync][project-files]") {
  TwoDevices devices;
  devices.there.put_location("Photos", 2);
  devices.share();
  holder::resource::LocationStore(devices.there.db, nullptr, &devices.there.git)
      .remove(kLocationId);
  devices.here.put_resource("Book", "A", 5);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(result.pull.changes.empty());
  CHECK_FALSE(holder::resource::LocationStore(devices.here.db, nullptr, &devices.here.git)
                  .get(kLocationId)
                  .has_value());
}

TEST_CASE(
    "An AI thread renamed on both devices reports the title not kept",
    "[sync][project-files]"
) {
  TwoDevices devices(GENERATE(false, true));
  devices.there.put_thread("Chat", 2);
  devices.share();
  devices.there.put_thread("Theirs", 5);
  devices.here.put_thread("Ours", 6);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK(holder::ai::AiThreadRepo(devices.here.db).get(kThreadId)->title == "Theirs");
  REQUIRE(result.pull.changes.clashes.size() == 1);
  CHECK(result.pull.changes.clashes[0].kind == "ai_data");
  CHECK(result.pull.changes.clashes[0].dropped_text == "Ours");
}

TEST_CASE("AI threads and messages changed on two devices are kept", "[sync][project-files]") {
  TwoDevices devices;
  devices.there.put_thread("Chat", 2);
  devices.there.messages().append(Device::message(kMessageId, "Hello"));
  devices.share();
  const auto thread_path = holder::ai::ai_thread_manifest_rel_path(kThreadId);

  SECTION("thread removed there, continued here") {
    devices.there.messages().remove(kMessageId);
    devices.there.remove_file(thread_path);
    devices.here.messages().append(Device::message(kSecondMessageId, "More"));
    const auto result = devices.here.pull(7);
    REQUIRE(result.succeeded());
    CHECK(holder::ai::AiThreadRepo(devices.here.db).get(kThreadId)->title == "Chat");
    CHECK(devices.here.messages().list_by_thread(kThreadId).size() == 1);
  }
  SECTION("message moved to Trash here, edited there") {
    auto edited = Device::message(kMessageId, "Edited");
    devices.there.messages().update(edited);
    devices.here.messages().trash(kMessageId, 6);
    REQUIRE(devices.here.pull(7).succeeded());
    const auto message = devices.here.messages().get(kMessageId);
    CHECK(message->content == "Edited");
    CHECK_FALSE(message->deleted_at);
  }
  SECTION("message edited here, moved to Trash there") {
    devices.there.messages().trash(kMessageId, 6);
    devices.here.messages().update(Device::message(kMessageId, "Edited"));
    REQUIRE(devices.here.pull(7).succeeded());
    const auto message = devices.here.messages().get(kMessageId);
    CHECK(message->content == "Edited");
    CHECK_FALSE(message->deleted_at);
  }
}
