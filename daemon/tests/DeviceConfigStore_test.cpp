#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiProviderSettingRepo.h"
#include "ai/AiRunnerRepo.h"
#include "http_test_helpers.h"
#include "platform/DeviceConfigStore.h"

#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include <filesystem>
#include <fstream>

TEST_CASE("DeviceConfigStore restores daemon settings into fresh SQLite", "[database][config]") {
  const auto dir = holder::test::make_temp_dir();
  const auto config_path = dir / "config" / "daemon-config.json";
  auto original = holder::test::open_db_with_schema(dir / "original.db");
  holder::ai::AiLocalModelConfigRepo(original).set("ollama:fast", std::nullopt, "ollama:deep", 10);

  holder::model::AiRunner runner;
  runner.runner_id = "manual-one";
  runner.name = "Office runner";
  runner.kind = "ollama";
  runner.base_url = "http://127.0.0.1:11434";
  runner.source = "manual";
  runner.enabled = true;
  runner.created_at = 11;
  runner.updated_at = 12;
  holder::ai::AiRunnerRepo(original).upsert(runner);
  holder::ai::AiProviderSettingRepo(original).upsert("provider-one", true, 13);
  const auto expected_local = holder::ai::AiLocalModelConfigRepo(original).get();
  REQUIRE(expected_local.has_value());

  holder::core::initialize_device_config(original, config_path);
  REQUIRE(std::filesystem::is_regular_file(config_path));

  auto rebuilt = holder::test::open_db_with_schema(dir / "rebuilt.db");
  holder::core::restore_device_config(rebuilt, config_path);
  const auto restored_local = holder::ai::AiLocalModelConfigRepo(rebuilt).get();
  REQUIRE(restored_local.has_value());
  REQUIRE(restored_local->fast_model == expected_local->fast_model);
  REQUIRE(restored_local->deep_model == expected_local->deep_model);
  const auto restored_runner = holder::ai::AiRunnerRepo(rebuilt).get(runner.runner_id);
  REQUIRE(restored_runner.has_value());
  REQUIRE(restored_runner->name == runner.name);
  const auto restored_provider = holder::ai::AiProviderSettingRepo(rebuilt).get("provider-one");
  REQUIRE(restored_provider.has_value());
  REQUIRE(restored_provider->enabled);
}

TEST_CASE("DeviceConfigStore persists later route-style mutations", "[database][config]") {
  const auto dir = holder::test::make_temp_dir();
  const auto config_path = dir / "daemon-config.json";
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::core::initialize_device_config(db, config_path);
  holder::ai::AiProviderSettingRepo(db).upsert("changed", true, 20);
  holder::core::persist_device_config(db);

  auto rebuilt = holder::test::open_db_with_schema(dir / "fresh.db");
  holder::core::restore_device_config(rebuilt, config_path);
  REQUIRE(holder::ai::AiProviderSettingRepo(rebuilt).get("changed")->enabled);
}

TEST_CASE(
    "DeviceConfigStore replaces manual settings and rejects unsupported versions",
    "[database][config]"
) {
  const auto root = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(root / "holder.db");
  const auto path = root / "config.json";
  holder::model::AiRunner runner;
  runner.runner_id = "manual";
  runner.name = "Manual";
  runner.kind = "ollama";
  runner.source = "manual";
  runner.created_at = runner.updated_at = 1;
  holder::ai::AiRunnerRepo(db).upsert(runner);
  holder::ai::AiProviderSettingRepo(db).upsert("provider", true, 1);
  std::ofstream(path) << R"({"version":2})";
  REQUIRE_THROWS(holder::core::restore_device_config(db, path));
  std::ofstream(path) << R"({"version":1,"manual_runners":[],"provider_settings":[]})";
  holder::core::restore_device_config(db, path);
  CHECK_FALSE(holder::ai::AiRunnerRepo(db).get("manual").has_value());
  CHECK_FALSE(holder::ai::AiProviderSettingRepo(db).get("provider").has_value());
}

TEST_CASE(
    "DeviceConfigStore keeps settings when a snapshot cannot be opened",
    "[database][config]"
) {
  const auto root = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(root / "holder.db");
  holder::ai::AiProviderSettingRepo settings(db);
  settings.upsert("provider", true, 1);

  CHECK_THROWS(holder::core::restore_device_config(db, root / "missing.json"));
  const auto setting = settings.get("provider");
  REQUIRE(setting);
  CHECK(setting->enabled);
}

TEST_CASE("DeviceConfigStore keeps a project's own language", "[database][config]") {
  using namespace holder::core;
  const auto dir = holder::test::make_temp_dir();
  const auto path = dir / "device.json";
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  initialize_device_config(db, path);
  set_primary_translation_language(db, "en");

  REQUIRE(set_project_translation_language(db, "a", "fr"));
  REQUIRE_FALSE(set_project_translation_language(db, "a", "fr"));
  CHECK(primary_translation_language("a") == "fr");
  CHECK(primary_translation_language("b") == "en");
  CHECK(primary_translation_language() == "en");

  // It outlives other changes, also of the daemon's language, and a restart.
  set_translation_gpu_enabled(db, true);
  set_cloud_ai_allowed(db, "b", false);
  set_primary_translation_language(db, "fr");
  REQUIRE(set_project_translation_language(db, "a", "en"));
  set_translation_gpu_enabled(db, false);
  initialize_device_config(db, path);
  CHECK(primary_translation_language("a") == "en");
  CHECK(primary_translation_language("b") == "fr");
  CHECK(project_translation_languages().size() == 1);

  REQUIRE(set_project_translation_language(db, "a", std::nullopt));
  REQUIRE_FALSE(set_project_translation_language(db, "a", std::nullopt));
  CHECK(primary_translation_language("a") == "fr");
  initialize_device_config(db, path);
  CHECK(project_translation_languages().empty());

  // A new config file starts without any.
  REQUIRE(set_project_translation_language(db, "a", "en"));
  initialize_device_config(db, dir / "new.json");
  CHECK(project_translation_languages().empty());
}

TEST_CASE("DeviceConfigStore keeps where cloud AI is allowed", "[database][config]") {
  using namespace holder::core;
  const auto dir = holder::test::make_temp_dir();
  const auto path = dir / "device.json";
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  initialize_device_config(db, path);
  CHECK(cloud_ai_allowed(std::nullopt));
  CHECK(cloud_ai_allowed("a"));

  set_cloud_ai_allowed(db, "a", false);
  CHECK_FALSE(cloud_ai_allowed("a"));
  CHECK(cloud_ai_allowed("b"));

  // A project's own choice wins both ways, and outlives a restart.
  set_cloud_ai_allowed(db, std::nullopt, false);
  set_cloud_ai_allowed(db, "b", true);
  initialize_device_config(db, path);
  CHECK_FALSE(cloud_ai_allowed(std::nullopt));
  CHECK_FALSE(cloud_ai_allowed("a"));
  CHECK(cloud_ai_allowed("b"));
  CHECK_FALSE(cloud_ai_allowed("c"));
  CHECK(cloud_access().projects.size() == 2);

  set_cloud_ai_allowed(db, "b", std::nullopt);
  CHECK_FALSE(cloud_ai_allowed("b"));
  set_cloud_ai_allowed(db, std::nullopt, true);
  CHECK(cloud_ai_allowed("b"));
  CHECK_FALSE(cloud_ai_allowed("a"));
  CHECK_THROWS_AS(set_cloud_ai_allowed(db, std::nullopt, std::nullopt), std::invalid_argument);

  // What was blocked before projects could be allowed stays blocked, also once it's saved again.
  const auto older = dir / "older.json";
  std::ofstream(older) << R"({"version": 1, "cloud_blocked_projects": ["old"]})";
  initialize_device_config(db, older);
  CHECK_FALSE(cloud_ai_allowed("old"));
  CHECK(cloud_ai_allowed("a"));
  persist_device_config(db);
  initialize_device_config(db, older);
  CHECK_FALSE(cloud_ai_allowed("old"));

  initialize_device_config(db, dir / "new.json");
  CHECK(cloud_ai_allowed("old"));
}

TEST_CASE("DeviceConfigStore rolls back a partial restore", "[database][config]") {
  const auto root = holder::test::make_temp_dir();
  const auto active = root / "active.json";
  const auto rejected = root / "rejected.json";
  auto db = holder::test::open_db_with_schema(root / "holder.db");
  holder::ai::AiLocalModelConfigRepo local(db);
  local.set("ollama:fast", std::nullopt, "ollama:deep", 10);
  const auto original_local = local.get();
  REQUIRE(original_local);
  holder::ai::AiRunnerRepo runners(db);
  holder::model::AiRunner runner;
  runner.runner_id = "manual";
  runner.name = "Manual runner";
  runner.kind = "ollama";
  runner.source = "manual";
  runner.created_at = runner.updated_at = 11;
  runners.upsert(runner);
  holder::ai::AiProviderSettingRepo settings(db);
  settings.upsert("existing", true, 12);
  holder::core::initialize_device_config(db, active);

  SECTION("initializing with an invalid provider setting") {
    std::ofstream(rejected
    ) << R"({"version":1,"provider_settings":[{"provider":"replacement","updated_at":20}]})";
    REQUIRE_THROWS(holder::core::initialize_device_config(db, rejected));
  }
  SECTION("recovering a provider setting rejected by SQLite") {
    std::ofstream(rejected) << R"({"version":1,"provider_settings":[)"
                            << R"({"provider":"replacement","enabled":true,"updated_at":20}]})";
    db.exec("CREATE TRIGGER reject_provider BEFORE INSERT ON ai_provider_settings "
            "WHEN NEW.provider = 'replacement' BEGIN SELECT RAISE(ABORT, 'rejected setting'); END;"
    );
    REQUIRE_THROWS(holder::core::restore_device_config(db, rejected));
  }

  const auto models = local.get();
  REQUIRE(models);
  CHECK(models->fast_model == original_local->fast_model);
  CHECK(models->deep_model == original_local->deep_model);
  CHECK(models->updated_at == original_local->updated_at);
  const auto manual = runners.get("manual");
  REQUIRE(manual);
  CHECK(manual->name == runner.name);
  const auto existing = settings.get("existing");
  REQUIRE(existing);
  CHECK(existing->enabled);
  CHECK(existing->updated_at == 12);
  CHECK_FALSE(settings.get("replacement"));

  settings.upsert("existing", false, 30);
  holder::core::persist_device_config(db);
  auto rebuilt = holder::test::open_db_with_schema(root / "fresh.db");
  holder::core::restore_device_config(rebuilt, active);
  const auto saved = holder::ai::AiProviderSettingRepo(rebuilt).get("existing");
  REQUIRE(saved);
  CHECK_FALSE(saved->enabled);
  CHECK(saved->updated_at == 30);
}

TEST_CASE("A Metal failure pauses GPU jobs until the preference changes", "[database][config]") {
  using namespace holder::core;
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  initialize_device_config(db, dir / "config.json");
  CHECK_FALSE(translation_gpu_attempt());

  set_translation_gpu_enabled(db, true);
  const auto first_attempt = translation_gpu_attempt();
  REQUIRE(first_attempt);
  suspend_translation_gpu(*first_attempt);
  CHECK(translation_gpu_enabled());
  CHECK_FALSE(translation_gpu_attempt());

  set_translation_gpu_enabled(db, true);
  CHECK_FALSE(translation_gpu_attempt());

  set_translation_gpu_enabled(db, false);
  set_translation_gpu_enabled(db, true);
  const auto new_attempt = translation_gpu_attempt();
  REQUIRE(new_attempt);
  CHECK(new_attempt != first_attempt);
  suspend_translation_gpu(*first_attempt);
  CHECK(translation_gpu_attempt() == new_attempt);

  set_translation_gpu_enabled(db, false);
}
