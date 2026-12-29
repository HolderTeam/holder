// The devices a project's devices gave access to its Git repository, recorded in the project.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "history/ProjectHistory.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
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

  contract::Project make(contract::NewProjectPrivacyMode mode) {
    contract::NewProject request;
    request.name = "Family";
    request.privacy_mode = mode;
    return contract::create_project(context, request);
  }
};

contract::ProjectDevice pixel(long long key_id = 101, long long added_at = 1000) {
  contract::ProjectDevice device;
  device.deploy_key_id = key_id;
  device.key_fingerprint = "SHA256:abc" + std::to_string(key_id);
  device.repository = "alice/family";
  device.device_name = "Pixel 6";
  device.host_user_id = 945574;
  device.host_login = "bob";
  device.request_number = 7;
  device.added_at = added_at;
  device.added_by = "alice";
  return device;
}

std::string read(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The ID of the project repository's latest commit.
std::string head(const contract::Project& project) {
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, project.root_path.c_str()) == 0);
  const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(
      raw,
      git_repository_free
  );
  git_oid oid{};
  REQUIRE(git_reference_name_to_id(&oid, repo.get(), "HEAD") == 0);
  return git_oid_tostr_s(&oid);
}

// The full message of the project repository's latest commit.
std::string head_message(const contract::Project& project) {
  git_repository* raw = nullptr;
  REQUIRE(git_repository_open(&raw, project.root_path.c_str()) == 0);
  const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(
      raw,
      git_repository_free
  );
  git_oid oid{};
  REQUIRE(git_reference_name_to_id(&oid, repo.get(), "HEAD") == 0);
  git_commit* commit = nullptr;
  REQUIRE(git_commit_lookup(&commit, repo.get(), &oid) == 0);
  const std::string message = git_commit_message(commit);
  git_commit_free(commit);
  return message;
}

std::filesystem::path record_file(const contract::Project& project, long long key_id) {
  return std::filesystem::path(project.root_path) / ".holder/devices" /
         (std::to_string(key_id) + ".json");
}

} // namespace

TEST_CASE("A recorded device is committed in the project and listed back", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);

  contract::record_project_device(host.context, project.project_id, pixel());
  std::ofstream(record_file(project, 101).parent_path() / "._101.json") << "left by macOS";

  const auto devices = contract::list_project_devices(host.context, project.project_id);
  REQUIRE(devices.size() == 1);
  CHECK(devices[0].deploy_key_id == 101);
  CHECK(devices[0].key_fingerprint == "SHA256:abc101");
  CHECK(devices[0].repository == std::optional<std::string>("alice/family"));
  CHECK(devices[0].device_name == std::optional<std::string>("Pixel 6"));
  CHECK(devices[0].host_user_id == std::optional<long long>(945574));
  CHECK(devices[0].host_login == std::optional<std::string>("bob"));
  CHECK(devices[0].request_number == std::optional<std::int32_t>(7));
  CHECK(devices[0].added_at == 1000);
  CHECK(devices[0].added_by == std::optional<std::string>("alice"));

  // Committed, so a sync shares it.
  host.git.open_or_init(project.root_path);
  CHECK(host.git.read_blob_at(head(project), ".holder/devices/101.json").has_value());
  CHECK(
      holder::history::classify_project_history_path(".holder/devices/101.json") ==
      holder::history::ProjectHistoryObjectKind::ProjectSettings
  );
}

TEST_CASE(
    "Devices list oldest first, and a second record for a key replaces it",
    "[contract][devices]"
) {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  contract::record_project_device(host.context, project.project_id, pixel(202, 2000));
  contract::record_project_device(host.context, project.project_id, pixel(101, 1000));
  auto renamed = pixel(202, 2000);
  renamed.device_name = "Laptop";
  contract::record_project_device(host.context, project.project_id, renamed);

  const auto devices = contract::list_project_devices(host.context, project.project_id);
  REQUIRE(devices.size() == 2);
  CHECK(devices[0].deploy_key_id == 101);
  CHECK(devices[1].deploy_key_id == 202);
  CHECK(devices[1].device_name == std::optional<std::string>("Laptop"));
}

TEST_CASE("A device without a requester keeps its optional fields empty", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  contract::ProjectDevice pasted;
  pasted.deploy_key_id = 5;
  pasted.key_fingerprint = "SHA256:pasted";
  pasted.added_at = 10;
  contract::record_project_device(host.context, project.project_id, pasted);

  const auto devices = contract::list_project_devices(host.context, project.project_id);
  REQUIRE(devices.size() == 1);
  CHECK_FALSE(devices[0].repository.has_value());
  CHECK_FALSE(devices[0].device_name.has_value());
  CHECK_FALSE(devices[0].host_user_id.has_value());
  CHECK_FALSE(devices[0].host_login.has_value());
  CHECK_FALSE(devices[0].request_number.has_value());
  CHECK_FALSE(devices[0].added_by.has_value());
}

TEST_CASE("Removing a device's record deletes and commits it", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  contract::record_project_device(host.context, project.project_id, pixel());

  contract::remove_project_device(host.context, project.project_id, 101);

  CHECK(contract::list_project_devices(host.context, project.project_id).empty());
  CHECK_FALSE(std::filesystem::exists(record_file(project, 101)));
  host.git.open_or_init(project.root_path);
  CHECK_FALSE(host.git.read_blob_at(head(project), ".holder/devices/101.json").has_value());
  CHECK_THROWS_AS(
      contract::remove_project_device(host.context, project.project_id, 101),
      contract::NotFound
  );
}

TEST_CASE("An encrypted project's device records are encrypted", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::EncryptedGit);
  contract::record_project_device(host.context, project.project_id, pixel());

  const auto stored = read(record_file(project, 101));
  const auto info = holder::project::ProjectRepo(host.db).get(project.project_id);
  REQUIRE(info.has_value());
  REQUIRE(info->project_key_id.has_value());
  const auto decoded = nlohmann::json::parse(
      holder::privacy::decrypt_project_blob(project.project_id, *info->project_key_id, stored)
  );
  CHECK(decoded.at("host_login") == "bob");
  CHECK(decoded.at("device_name") == "Pixel 6");
  // Nor does the commit name it.
  CHECK(head_message(project).find("Pixel 6") == std::string::npos);
  CHECK(head_message(project).find("abc101") == std::string::npos);
  contract::remove_project_device(host.context, project.project_id, 101);
  CHECK(head_message(project).find("101") == std::string::npos);
  contract::record_project_device(host.context, project.project_id, pixel());
  const auto devices = contract::list_project_devices(host.context, project.project_id);
  REQUIRE(devices.size() == 1);
  CHECK(devices[0].host_login == std::optional<std::string>("bob"));
}

TEST_CASE("A damaged device record is reported, not skipped", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  contract::record_project_device(host.context, project.project_id, pixel());
  std::ofstream(record_file(project, 101), std::ios::trunc) << "{not json";

  CHECK_THROWS_AS(
      contract::list_project_devices(host.context, project.project_id),
      contract::DataCorrupted
  );
}

TEST_CASE("An unknown project's devices are NotFound", "[contract][devices]") {
  Host host;
  CHECK_THROWS_AS(contract::list_project_devices(host.context, "missing"), contract::NotFound);
  CHECK_THROWS_AS(
      contract::record_project_device(host.context, "missing", pixel()),
      contract::NotFound
  );
}

TEST_CASE("A recovered project that hasn't pulled can't record devices", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  const auto pending = std::filesystem::path(project.root_path) /
                       holder::project::kPendingRecoveryPath;
  std::filesystem::create_directories(pending.parent_path());
  std::ofstream(pending) << "pending";

  CHECK_THROWS_AS(
      contract::record_project_device(host.context, project.project_id, pixel()),
      contract::Conflict
  );
  CHECK_FALSE(std::filesystem::exists(record_file(project, 101)));
}

TEST_CASE("Recording a key again keeps what the earlier record knew", "[contract][devices]") {
  Host host;
  const auto project = host.make(contract::NewProjectPrivacyMode::Plain);
  contract::record_project_device(host.context, project.project_id, pixel(101, 1000));

  // The same key, pasted later: no requester, a later time.
  contract::ProjectDevice pasted;
  pasted.deploy_key_id = 101;
  pasted.key_fingerprint = "SHA256:abc101";
  pasted.added_at = 5000;
  pasted.added_by = "carol";
  const auto stored = contract::record_project_device(host.context, project.project_id, pasted);

  CHECK(stored.host_user_id == std::optional<long long>(945574));
  const auto devices = contract::list_project_devices(host.context, project.project_id);
  REQUIRE(devices.size() == 1);
  CHECK(devices[0].host_user_id == std::optional<long long>(945574));
  CHECK(devices[0].host_login == std::optional<std::string>("bob"));
  CHECK(devices[0].request_number == std::optional<std::int32_t>(7));
  CHECK(devices[0].repository == std::optional<std::string>("alice/family"));
  CHECK(devices[0].device_name == std::optional<std::string>("Pixel 6"));
  CHECK(devices[0].added_by == std::optional<std::string>("carol"));
  CHECK(devices[0].added_at == 1000);
}
