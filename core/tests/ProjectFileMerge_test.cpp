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
#include "card/CardPaths.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSettings.h"
#include "project/ProjectStore.h"
#include "project/ProjectSyncRepo.h"
#include "resource/LocationStore.h"
#include "resource/ResourceStore.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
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

  std::string read(const std::string& path) const {
    std::ifstream input(root / path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  }

  // As Holder did before it encrypted AI messages.
  void save_unencrypted(const std::string& path, const std::string& change = "") {
    git.write_file(path, holder::ai::decode_ai_message_file(project(), read(path)) + change);
    git.stage_path(path);
    git.commit("Save as an older Holder did");
  }

  void set_autocrlf() {
    git_repository* repo = nullptr;
    git_config* config = nullptr;
    REQUIRE(git_repository_open(&repo, root.string().c_str()) == 0);
    REQUIRE(git_repository_config(&config, repo) == 0);
    REQUIRE(git_config_set_bool(config, "core.autocrlf", true) == 0);
    git_config_free(config);
    git_repository_free(repo);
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

TEST_CASE(
    "Card titles stay out of Git's history when two devices disagree about it",
    "[sync][project-files][project-settings]"
) {
  TwoDevices devices(true);
  devices.share();
  const auto set = [](auto& device, bool on) {
    REQUIRE(holder::project::write_project_settings(device.git, device.project(), {on}));
  };
  const bool on_here = GENERATE(false, true);
  CAPTURE(on_here);
  for (auto* device : {&devices.here, &devices.there})
    set(*device, true);
  set(on_here ? devices.there : devices.here, false);
  const auto result = devices.here.pull(7);
  REQUIRE(result.succeeded());
  CHECK_FALSE(
      holder::project::read_project_settings(devices.here.project()).card_titles_in_git_history
  );
  const auto& clashes = result.pull.changes.clashes;
  REQUIRE(clashes.size() == 1);
  CHECK(clashes[0].field == "card_titles_in_git_history");
  CHECK(clashes[0].kept_this_device == !on_here);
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
  TwoDevices devices(GENERATE(false, true));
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

TEST_CASE("A ._ file beside every record doesn't stop a sync", "[sync][project-files]") {
  const bool encrypted = GENERATE(false, true);
  INFO("encrypted=" << encrypted);
  TwoDevices devices(encrypted);
  auto& there = devices.there;
  auto& here = devices.here;
  there.put_resource("Book", "A", 2);
  there.put_location("Shelf", 2);
  there.put_thread("Chat", 2);
  there.messages().append(Device::message(kMessageId, "hello"));
  there.messages().append(Device::message(kSecondMessageId, "in Trash"));
  there.messages().trash(kSecondMessageId, 3);
  devices.share();

  // As macOS leaves them on a USB stick.
  std::vector<std::string> left;
  for (const auto* folder : {"resources", "locations", "ai_threads", "ai_messages", "trash"}) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(here.root / folder)) {
      if (!entry.is_regular_file()) continue;
      const auto path = entry.path().parent_path() / ("._" + entry.path().filename().string());
      left.push_back(path.lexically_relative(here.root).generic_string());
    }
  }
  REQUIRE(left.size() == 5);
  for (const auto& path : left)
    std::ofstream(here.root / path, std::ios::binary) << std::string("\0\5\x16\7", 4);

  SECTION("only the other device changed") {}
  SECTION("both changed") { here.put_thread("Renamed chat", 4); }
  there.put_resource("Book, second edition", "A", 4);
  const auto result = here.pull(5);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  CHECK(here.resource()->resource.label == "Book, second edition");
  CHECK(here.messages().get(kMessageId)->content == "hello");

  CHECK(holder::ai::encrypt_plain_ai_messages(here.git, here.project()) == 0);
  holder::git::GitRepo repo;
  repo.open_existing(here.root);
  for (const auto& path : left) {
    INFO(path);
    CHECK(std::filesystem::exists(here.root / path));
    CHECK_FALSE(repo.read_blob_at(*repo.head_oid(), path).has_value());
  }
}

TEST_CASE("AI messages in an encrypted project are encrypted in Git", "[ai][privacy]") {
  TwoDevices devices(true);
  auto& device = devices.there;
  device.put_thread("Chat", 2);
  const auto path = holder::core::ai_message_rel_path(kMessageId);
  const auto trash_path = holder::core::ai_message_trash_rel_path(kMessageId);
  const auto in_file = [&](const std::string& file) {
    std::ifstream input(device.root / file, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  };
  const auto check = [&](const std::string& file, const std::string& text) {
    const auto raw = in_file(file);
    CHECK(raw.starts_with("HolderPriv1\n"));
    CHECK(raw.find(text) == std::string::npos);
    CHECK(
        holder::ai::decode_ai_message_file(device.project(), raw).find(text) != std::string::npos
    );
  };
  device.messages().append(Device::message(kMessageId, "secret one"));
  check(path, "secret one");
  device.messages().update(Device::message(kMessageId, "secret two"));
  check(path, "secret two");
  device.messages().update_links(kMessageId);
  check(path, "secret two");
  device.messages().trash(kMessageId, 5);
  check(trash_path, "secret two");
  device.messages().restore(kMessageId);
  check(path, "secret two");

  devices.share();
  CHECK(devices.here.messages().get(kMessageId)->content == "secret two");
}

TEST_CASE("An interrupted encryption never pushes the unencrypted message", "[ai][privacy]") {
  TwoDevices devices(true);
  auto& device = devices.there;
  device.put_thread("Chat", 2);
  device.messages().append(Device::message(kMessageId, "secret words"));
  const auto path = holder::core::ai_message_rel_path(kMessageId);
  const auto encrypted = device.read(path);
  device.save_unencrypted(path);
  const auto trash = holder::core::ai_message_trash_rel_path(kMessageId);
  const auto in_head = [&] {
    std::string found;
    for (const auto* folder : {"ai_messages", "trash/ai_messages"})
      holder::git::GitRepo::visit_head_files(
          device.root,
          folder,
          [&](const std::string&, std::string_view bytes) {
            found += bytes;
          }
      );
    return found;
  };
  REQUIRE(in_head().find("secret words") != std::string::npos);

  SECTION("before it was staged") { device.git.write_file(path, encrypted); }
  SECTION("before it was committed") {
    device.git.write_file(path, encrypted);
    device.git.stage_path(path);
  }
  SECTION("while the message went to Trash") {
    device.git.write_file(trash, encrypted);
    std::filesystem::remove(device.root / path);
  }
  SECTION("while the message came back from Trash") {
    device.messages().trash(kMessageId, 4);
    device.save_unencrypted(trash);
    device.git.write_file(path, encrypted);
    std::filesystem::remove(device.root / trash);
  }
  CHECK(holder::ai::encrypt_plain_ai_messages(device.git, device.project()) == 1);
  // The message is still there, encrypted, and only once.
  CHECK(in_head() == encrypted);
  CHECK(holder::ai::encrypt_plain_ai_messages(device.git, device.project()) == 0);
}

TEST_CASE("Encrypting a message again isn't an edit", "[ai][privacy][sync]") {
  const bool autocrlf = GENERATE(false, true);
  const bool trashed_here = GENERATE(false, true);
  INFO("core.autocrlf=" << autocrlf << ", trashed here=" << trashed_here);
  TwoDevices devices(true);
  auto& there = devices.there;
  auto& here = devices.here;
  there.put_thread("Chat", 2);
  auto message = Device::message(kMessageId, "first line\nsecond line");
  there.messages().append(message);
  const auto path = holder::core::ai_message_rel_path(kMessageId);
  there.save_unencrypted(path);
  // Git for Windows checks files out with other line endings.
  if (autocrlf) {
    here.git.open_or_init(here.root);
    here.set_autocrlf();
  }
  devices.share();

  auto& trashes = trashed_here ? here : there;
  auto& encrypts = trashed_here ? there : here;
  trashes.messages().trash(kMessageId, 4);
  CHECK(holder::ai::encrypt_plain_ai_messages(encrypts.git, encrypts.project()) > 0);
  const auto result = here.pull(5);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  CHECK(result.pull.changes.clashes.empty());
  CHECK_FALSE(std::filesystem::exists(here.root / path));
  REQUIRE(here.messages().get(kMessageId));
  CHECK(here.messages().get(kMessageId)->deleted_at);
}

TEST_CASE(
    "A location removed here and only saved again there stays if used",
    "[sync][project-files]"
) {
  TwoDevices devices(true);
  devices.there.put_location("Photos", 2);
  devices.share();
  const auto path = "locations/22/22/" + std::string(kLocationId) + ".json";
  REQUIRE(std::filesystem::exists(devices.here.root / path));
  // Saving it again encrypts it anew, and the other device starts using it.
  const auto again = holder::privacy::encrypt_project_blob(
      devices.there.project().project_id,
      *devices.there.project().project_key_id,
      holder::privacy::decrypt_project_blob(
          devices.there.project().project_id,
          *devices.there.project().project_key_id,
          devices.there.read(path)
      )
  );
  devices.there.git.write_file(path, again);
  devices.there.git.stage_path(path);
  devices.there.git.commit("Save it again");
  const bool used = GENERATE(false, true);
  if (used) devices.there.use_location();
  devices.here.remove_file(path);
  const auto result = devices.here.pull(5);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  CHECK(std::filesystem::exists(devices.here.root / path) == used);
  CHECK(result.pull.changes.clashes.size() == (used ? 1 : 0));
}

TEST_CASE("Cards are settled before other files", "[sync][project-files]") {
  TwoDevices devices;
  auto& there = devices.there;
  auto& here = devices.here;
  const auto save_card = [](Device& device, const std::string& body, bool create) {
    holder::card::CardStore cards(device.db, &device.fts, nullptr, &device.git);
    holder::model::Card card;
    card.card_id = kMessageId;
    card.project_id = device.project().project_id;
    card.title = "Card";
    card.created_at = card.updated_at = 1;
    if (create) {
      cards.create(card, body);
    } else {
      cards.update_content(kMessageId, body, std::nullopt, 3);
    }
  };
  save_card(there, "text\n", true);
  there.put_resource("Book", "A", 2);
  devices.share();
  save_card(there, "their text\n", false);
  save_card(here, "my text\n", false);
  there.put_resource("Book", "Theirs", 3);
  here.put_resource("Mine", "A", 3);
  const auto result = here.pull(5);
  INFO(result.pull.error_message.value_or(""));
  REQUIRE(result.succeeded());
  CHECK(result.pull.changes.conflict_copy_ids.size() == 1);
  CHECK(here.resource()->resource.label == "Mine");
  // So that a failure in one never costs this device its card edits.
  holder::git::GitRepo repo;
  repo.open_or_init(here.root);
  const auto last = repo.history_all(1, std::nullopt, 1).commits.at(0);
  CHECK(last.message.starts_with("Merge project files changed on two devices"));
  // The copy is still in Git after it.
  const auto copy = holder::core::card_rel_path(result.pull.changes.conflict_copy_ids.at(0));
  CHECK(here.git.read_blob_at(repo.head_oid().value(), copy).has_value());
}

TEST_CASE("AI messages an older Holder saved unencrypted still sync", "[ai][privacy]") {
  TwoDevices devices(true);
  auto& there = devices.there;
  there.put_thread("Chat", 2);
  const auto path = holder::core::ai_message_rel_path(kMessageId);
  const auto trash_path = holder::core::ai_message_trash_rel_path(kSecondMessageId);
  there.messages().append(Device::message(kMessageId, "old words"));
  there.messages().append(Device::message(kSecondMessageId, "old trash"));
  there.messages().trash(kSecondMessageId, 4);
  there.save_unencrypted(path);
  there.save_unencrypted(trash_path);
  // The push check stops them now.
  CHECK_FALSE(holder::privacy::run_encryption_safety_check(there.root.string()).ok);

  // Reading them used to fail the pull.
  devices.share();
  CHECK(devices.here.messages().get(kMessageId)->content == "old words");

  // A push encrypts them first, so it isn't blocked.
  const auto bare = devices.dir / "bare.git";
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, bare.string().c_str(), 1) == 0);
  git_repository_free(repo);
  auto& here = devices.here;
  holder::project::ProjectRepo(here.db)
      .update_git_remote(here.project().project_id, bare.string(), 5);
  const auto pushed = holder::sync::run_project_sync(
      here.db,
      &here.fts,
      here.git,
      here.project().project_id,
      {.pull = false, .push = true, .branch = "", .now = 6}
  );
  INFO(pushed.push.error_message.value_or(""));
  REQUIRE(pushed.succeeded());
  CHECK(holder::privacy::run_encryption_safety_check(here.root.string()).ok);
  CHECK(holder::ai::encrypt_plain_ai_messages(here.git, here.project()) == 0);

  // Meanwhile the older Holder edits one, still unencrypted: its edit is kept.
  there.save_unencrypted(path, "and more");
  holder::project::ProjectRepo(here.db)
      .update_git_remote(here.project().project_id, there.root.string(), 7);
  const auto pulled = here.pull(8);
  INFO(pulled.pull.error_message.value_or(""));
  REQUIRE(pulled.succeeded());
  CHECK(pulled.pull.changes.clashes.empty());
  CHECK(here.messages().get(kMessageId)->content == "old wordsand more");
}

TEST_CASE("A message isn't saved unencrypted when the key is missing", "[ai][privacy]") {
  TwoDevices devices(true);
  auto& device = devices.there;
  device.put_thread("Chat", 2);
  device.messages().append(Device::message(kMessageId, "before"));
  device.db.exec("UPDATE projects SET project_key_id = NULL;");
  CHECK_THROWS(device.messages().append(Device::message(kSecondMessageId, "secret")));
  CHECK_THROWS(device.messages().update(Device::message(kMessageId, "secret")));
  CHECK_FALSE(
      std::filesystem::exists(device.root / holder::core::ai_message_rel_path(kSecondMessageId))
  );
  CHECK_FALSE(device.messages().get(kSecondMessageId));
  CHECK(device.messages().get(kMessageId)->content == "before");
}
