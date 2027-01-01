#pragma once

#include "platform/Db.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace holder::core {

// Makes non-secret daemon settings durable outside the disposable SQLite
// projection. initialize_device_config installs the process-wide path used by
// route handlers and either imports an existing file or creates the initial
// file from a pre-upgrade database. A successful restore applies all settings
// in one SQLite transaction.
void initialize_device_config(holder::platform::Db& db, const std::filesystem::path& path);
void persist_device_config(holder::platform::Db& db);
void restore_device_config(holder::platform::Db& db, const std::filesystem::path& path);
struct CloudAccess {
  bool allowed = true;
  // By project ID, for the projects with a choice of their own.
  std::map<std::string, bool> projects;
};
CloudAccess cloud_access();
// Without a project: outside any, or in one without a choice of its own.
bool cloud_ai_allowed(const std::optional<std::string>& project_id);
// Nothing for [allowed] removes a project's own choice.
void set_cloud_ai_allowed(
    holder::platform::Db& db,
    const std::optional<std::string>& project_id,
    std::optional<bool> allowed
);
bool translation_gpu_enabled();
// An attempt is valid only while the same GPU preference is active.
std::optional<std::size_t> translation_gpu_attempt();
void suspend_translation_gpu(std::size_t attempt);
void set_translation_gpu_enabled(holder::platform::Db& db, bool enabled);
std::string primary_translation_language();
// The project's own, or else the daemon's.
std::string primary_translation_language(const std::string& project_id);
std::map<std::string, std::string> project_translation_languages();
// Nothing for the daemon's again. True if this changed anything.
bool set_project_translation_language(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::optional<std::string>& language
);
bool set_primary_translation_language(
    holder::platform::Db& db,
    std::string language,
    bool seed_if_unset = false
);

} // namespace holder::core
