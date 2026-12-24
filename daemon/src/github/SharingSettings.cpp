#include "github/SharingSettings.h"

#include "platform/Fs.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <stdexcept>

namespace holder::github {
namespace {

// GitHub's names ignore case, and are ASCII.
std::string lower(std::string text) {
  std::ranges::transform(text, text.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return text;
}

} // namespace

SharingSettings::SharingSettings(std::filesystem::path path)
    : path_(std::move(path)) {}

std::vector<SharingSettings::Choice> SharingSettings::read() const {
  const holder::core::RealFs fs;
  if (!fs.exists(path_)) return {};
  const auto body = nlohmann::json::parse(fs.read_file(path_));
  if (body.at("version") != 1) throw std::runtime_error("it was written by a newer Holder");
  std::vector<Choice> choices;
  for (const auto& choice : body.at("automatic_approval"))
    choices.emplace_back(
        choice.at("project_id").get<std::string>(),
        choice.at("repository").get<std::string>()
    );
  return choices;
}

bool SharingSettings::automatic_approval(
    const std::string& project_id,
    const std::string& repository
) const {
  std::lock_guard lock(mutex_);
  try {
    const auto choices = read();
    return std::ranges::find(choices, Choice{project_id, lower(repository)}) != choices.end();
  } catch (const std::exception& error) {
    spdlog::warn("automatic approval is off: couldn't read the setting: {}", error.what());
    return false;
  }
}

void SharingSettings::set_automatic_approval(
    const std::string& project_id,
    const std::string& repository,
    bool on
) {
  std::lock_guard lock(mutex_);
  try {
    auto choices = read();
    const Choice choice{project_id, lower(repository)};
    std::erase(choices, choice);
    if (on) choices.push_back(choice);
    auto saved = nlohmann::json::array();
    for (const auto& [project, repo] : choices)
      saved.push_back({{"project_id", project}, {"repository", repo}});
    const nlohmann::json body{{"version", 1}, {"automatic_approval", std::move(saved)}};
    const holder::core::RealFs fs;
    fs.create_directories(path_.parent_path());
    fs.write_file(path_, body.dump(2) + "\n");
  } catch (const std::exception& error) {
    throw std::runtime_error(std::string("Couldn't save the sharing setting: ") + error.what());
  }
}

} // namespace holder::github
