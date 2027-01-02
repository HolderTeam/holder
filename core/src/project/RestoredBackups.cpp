#include "project/RestoredBackups.h"

#include "platform/Fs.h"
#include "platform/PathText.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <exception>
#include <filesystem>

namespace holder::project {
namespace {

using nlohmann::json;

std::filesystem::path note_of(const holder::model::Project& project) {
  return path_from_utf8(project.root_path) / kRestoredBackupsPath;
}

json nullable(const std::optional<std::string>& value) { return value ? json(*value) : json(); }

std::optional<std::string> text(const json& object, const char* key) {
  const auto& value = object.at(key);
  return value.is_null() ? std::nullopt : std::make_optional(value.get<std::string>());
}

} // namespace

std::vector<RestoredBackup> restored_backups(const holder::model::Project& project) {
  std::vector<RestoredBackup> out;
  const auto note = note_of(project);
  if (!std::filesystem::exists(note)) return out;
  try {
    const auto saved = json::parse(holder::core::RealFs().read_file(note));
    for (const auto& item : saved.at("backups"))
      out.push_back(
          {item.at("id").get<std::string>(),
           item.at("project_id").get<std::string>(),
           text(item, "commit"),
           text(item, "synced_commit"),
           item.at("new_ids").get<std::map<std::string, std::string>>()}
      );
  } catch (const std::exception& error) {
    spdlog::warn("Can't read which backups are in {}: {}", project.project_id, error.what());
    return {};
  }
  return out;
}

void note_restored_backup(const holder::model::Project& project, const RestoredBackup& backup) {
  auto all = restored_backups(project);
  std::erase_if(all, [&](const auto& earlier) {
    return earlier.id == backup.id;
  });
  all.push_back(backup);
  auto items = json::array();
  for (const auto& item : all)
    items.push_back(
        {{"id", item.id},
         {"project_id", item.project_id},
         {"commit", nullable(item.commit)},
         {"synced_commit", nullable(item.synced_commit)},
         {"new_ids", item.new_ids}}
    );
  holder::core::RealFs().write_file(
      note_of(project),
      json{{"version", 1}, {"backups", std::move(items)}}.dump()
  );
}

} // namespace holder::project
