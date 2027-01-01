#include "platform/DeviceConfigStore.h"

#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiProviderSettingRepo.h"
#include "ai/AiRunnerRepo.h"
#include "platform/Fs.h"
#include "platform/Tx.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#else
#include <process.h>
#endif

namespace holder::core {
namespace {

// A fixed ".tmp" name would let two concurrent writers race on the same temp file
// before either atomic rename happens, corrupting it. Make each writer's temp file
// unique.
std::string unique_temp_suffix() {
  static std::atomic<unsigned long long> counter{0};
#ifdef _WIN32
  const auto pid = static_cast<unsigned long>(::_getpid());
#else
  const auto pid = static_cast<unsigned long>(::getpid());
#endif
  return "." + std::to_string(pid) + "." + std::to_string(counter.fetch_add(1));
}

std::mutex config_mutex;
std::optional<std::filesystem::path> configured_path;
std::optional<std::string> primary_language;
// By project ID, for the projects that have their own.
std::map<std::string, std::string> project_languages;
bool translation_gpu = false;
bool translation_gpu_suspended = false;
std::size_t translation_gpu_generation = 0;
CloudAccess cloud;

void update_translation_gpu(bool enabled) {
  if (translation_gpu == enabled) return;
  translation_gpu = enabled;
  translation_gpu_suspended = false;
  ++translation_gpu_generation;
}

nlohmann::json optional_string_json(const std::optional<std::string>& value) {
  return value.has_value() ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

void restrict_file(const std::filesystem::path& path) {
#ifndef _WIN32
  // LCOV_EXCL_START: requires chmod fault injection.
  if (::chmod(path.c_str(), S_IRUSR | S_IWUSR) != 0) {
    throw std::runtime_error("failed to restrict device config permissions: " + path.string());
  }
  // LCOV_EXCL_STOP
#else
  (void)path;
#endif
}

nlohmann::json snapshot(holder::platform::Db& db, const std::optional<std::string>& language) {
  // LCOV_EXCL_START: GCC reports initializer-list exception cleanup as an unexecuted duplicate.
  nlohmann::json body = {
      {"version", 1},
      {"local_model", nullptr},
      {"manual_runners", nlohmann::json::array()},
      {"provider_settings", nlohmann::json::array()},
  };
  // LCOV_EXCL_STOP
  if (language) body["primary_translation_language"] = *language;
  if (const auto config = holder::ai::AiLocalModelConfigRepo(db).get(); config.has_value()) {
    body["local_model"] = {
        {"fast_model", optional_string_json(config->fast_model)},
        {"strong_model", optional_string_json(config->strong_model)},
        {"deep_model", optional_string_json(config->deep_model)},
        {"updated_at", config->updated_at},
    };
  }
  for (const auto& runner : holder::ai::AiRunnerRepo(db).list()) {
    if (runner.source == "auto_local") continue;
    body["manual_runners"].push_back({
        {"runner_id", runner.runner_id},
        {"name", runner.name},
        {"kind", runner.kind},
        {"base_url", optional_string_json(runner.base_url)},
        {"source", runner.source},
        {"enabled", runner.enabled},
        {"created_at", runner.created_at},
        {"updated_at", runner.updated_at},
    });
  }
  for (const auto& setting : holder::ai::AiProviderSettingRepo(db).list()) {
    body["provider_settings"].push_back({
        {"provider", setting.provider},
        {"enabled", setting.enabled},
        {"updated_at", setting.updated_at},
    });
  }
  return body;
}

void write_snapshot(
    holder::platform::Db& db,
    const std::filesystem::path& path,
    const std::optional<std::string>& language,
    const std::map<std::string, std::string>& languages_by_project,
    const CloudAccess& cloud_choices,
    bool gpu_enabled
) {
  auto body = snapshot(db, language);
  if (!languages_by_project.empty()) body["project_translation_languages"] = languages_by_project;
  if (gpu_enabled) body["translation_gpu_enabled"] = true;
  if (!cloud_choices.allowed) body["cloud_allowed"] = false;
  if (!cloud_choices.projects.empty()) body["project_cloud_allowed"] = cloud_choices.projects;
  std::filesystem::create_directories(path.parent_path());
  auto temporary = path;
  temporary += ".tmp" + unique_temp_suffix();
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("failed to write device config: " + temporary.string());
    out << body.dump(2) << '\n';
    out.flush();
    if (!out) throw std::runtime_error("failed to flush device config: " + temporary.string());
  }
  restrict_file(temporary);
  const auto ec = holder::core::replace_file(temporary, path);
  // LCOV_EXCL_START: requires atomic rename syscall fault injection.
  if (ec) {
    throw std::runtime_error("failed to replace device config: " + ec.message());
  }
  // LCOV_EXCL_STOP
  restrict_file(path);
}

std::optional<std::string> optional_string(const nlohmann::json& body, const char* key) {
  if (!body.contains(key) || body.at(key).is_null()) return std::nullopt;
  return body.at(key).get<std::string>();
}

void restore_unlocked(holder::platform::Db& db, const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("failed to open device config: " + path.string());
  const auto body = nlohmann::json::parse(in);
  if (body.value("version", 0) != 1) {
    throw std::runtime_error("unsupported device config version: " + path.string());
  }
  std::optional<std::string> language;
  if (body.contains("primary_translation_language"))
    language = body.at("primary_translation_language").get<std::string>();

  auto own_languages =
      body.value("project_translation_languages", std::map<std::string, std::string>{});
  const bool gpu_enabled = body.value("translation_gpu_enabled", false);
  CloudAccess access{
      body.value("cloud_allowed", true),
      body.value("project_cloud_allowed", std::map<std::string, bool>{})
  };
  // Blocked before a project could also be allowed.
  for (const auto& project : body.value("cloud_blocked_projects", std::set<std::string>{}))
    access.projects.emplace(project, false);
  holder::platform::Tx tx(db);
  holder::ai::AiLocalModelConfigRepo local(db);
  if (body.contains("local_model") && !body.at("local_model").is_null()) {
    const auto& value = body.at("local_model");
    local.set(
        optional_string(value, "fast_model"),
        optional_string(value, "strong_model"),
        optional_string(value, "deep_model"),
        value.at("updated_at").get<long long>()
    );
  } else {
    local.clear();
  }

  holder::ai::AiRunnerRepo runners(db);
  for (const auto& existing : runners.list()) {
    if (existing.source != "auto_local") runners.remove(existing.runner_id);
  }
  for (const auto& value : body.value("manual_runners", nlohmann::json::array())) {
    holder::model::AiRunner runner;
    runner.runner_id = value.at("runner_id").get<std::string>();
    runner.name = value.at("name").get<std::string>();
    runner.kind = value.at("kind").get<std::string>();
    runner.base_url = optional_string(value, "base_url");
    runner.source = value.at("source").get<std::string>();
    runner.enabled = value.at("enabled").get<bool>();
    runner.created_at = value.at("created_at").get<long long>();
    runner.updated_at = value.at("updated_at").get<long long>();
    runners.upsert(runner);
  }

  holder::ai::AiProviderSettingRepo settings(db);
  for (const auto& existing : settings.list())
    settings.remove(existing.provider);
  for (const auto& value : body.value("provider_settings", nlohmann::json::array())) {
    settings.upsert(
        value.at("provider").get<std::string>(),
        value.at("enabled").get<bool>(),
        value.at("updated_at").get<long long>()
    );
  }
  tx.commit();
  primary_language = std::move(language);
  project_languages = std::move(own_languages);
  update_translation_gpu(gpu_enabled);
  cloud = std::move(access);
}

} // namespace

void initialize_device_config(holder::platform::Db& db, const std::filesystem::path& path) {
  std::lock_guard lock(config_mutex);
  if (std::filesystem::exists(path)) {
    restore_unlocked(db, path);
  } else {
    write_snapshot(db, path, std::nullopt, {}, {}, false);
    update_translation_gpu(false);
    cloud = {};
    primary_language.reset();
    project_languages.clear();
  }
  configured_path = path;
}

void persist_device_config(holder::platform::Db& db) {
  std::lock_guard lock(config_mutex);
  if (!configured_path.has_value()) return;
  write_snapshot(db, *configured_path, primary_language, project_languages, cloud, translation_gpu);
}

void restore_device_config(holder::platform::Db& db, const std::filesystem::path& path) {
  std::lock_guard lock(config_mutex);
  restore_unlocked(db, path);
}

CloudAccess cloud_access() {
  std::lock_guard lock(config_mutex);
  return cloud;
}

bool cloud_ai_allowed(const std::optional<std::string>& project_id) {
  std::lock_guard lock(config_mutex);
  if (!project_id) return cloud.allowed;
  const auto own = cloud.projects.find(*project_id);
  return own != cloud.projects.end() ? own->second : cloud.allowed;
}

void set_cloud_ai_allowed(
    holder::platform::Db& db,
    const std::optional<std::string>& project_id,
    std::optional<bool> allowed
) {
  std::lock_guard lock(config_mutex);
  auto next = cloud;
  if (project_id && allowed)
    next.projects.insert_or_assign(*project_id, *allowed);
  else if (project_id)
    next.projects.erase(*project_id);
  else if (allowed)
    next.allowed = *allowed;
  else
    throw std::invalid_argument("cloud_allowed is required without a project.");
  if (configured_path)
    write_snapshot(
        db,
        *configured_path,
        primary_language,
        project_languages,
        next,
        translation_gpu
    );
  cloud = std::move(next);
}

bool translation_gpu_enabled() {
  std::lock_guard lock(config_mutex);
  return translation_gpu;
}

std::optional<std::size_t> translation_gpu_attempt() {
  std::lock_guard lock(config_mutex);
  if (!translation_gpu || translation_gpu_suspended) return std::nullopt;
  return translation_gpu_generation;
}

void suspend_translation_gpu(std::size_t attempt) {
  std::lock_guard lock(config_mutex);
  if (translation_gpu && translation_gpu_generation == attempt) translation_gpu_suspended = true;
}

void set_translation_gpu_enabled(holder::platform::Db& db, bool enabled) {
  std::lock_guard lock(config_mutex);
  if (translation_gpu == enabled) return;
  if (configured_path)
    write_snapshot(db, *configured_path, primary_language, project_languages, cloud, enabled);
  update_translation_gpu(enabled);
}

std::string primary_translation_language() {
  std::lock_guard lock(config_mutex);
  return primary_language.value_or("en");
}

std::string primary_translation_language(const std::string& project_id) {
  std::lock_guard lock(config_mutex);
  const auto own = project_languages.find(project_id);
  return own != project_languages.end() ? own->second : primary_language.value_or("en");
}

std::map<std::string, std::string> project_translation_languages() {
  std::lock_guard lock(config_mutex);
  return project_languages;
}

bool set_project_translation_language(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::optional<std::string>& language
) {
  std::lock_guard lock(config_mutex);
  auto next = project_languages;
  if (language)
    next.insert_or_assign(project_id, *language);
  else
    next.erase(project_id);
  if (next == project_languages) return false;
  if (configured_path)
    write_snapshot(db, *configured_path, primary_language, next, cloud, translation_gpu);
  project_languages = std::move(next);
  return true;
}

bool set_primary_translation_language(
    holder::platform::Db& db,
    std::string language,
    bool seed_if_unset
) {
  std::lock_guard lock(config_mutex);
  if ((seed_if_unset && primary_language) || primary_language == language) return false;
  const bool changed = primary_language.value_or("en") != language;
  if (configured_path)
    write_snapshot(db, *configured_path, language, project_languages, cloud, translation_gpu);
  primary_language = std::move(language);
  return changed;
}

} // namespace holder::core
