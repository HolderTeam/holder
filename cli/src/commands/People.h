#pragma once

#include "commands/Support.h"

namespace holder::cli::people {

std::string ask(const std::string& prompt);
bool confirm(const std::string& prompt);

struct Project {
  const holder::core::Paths& paths;
  std::string base;

  Project(const holder::core::Paths& paths, const std::string& project_id);
  nlohmann::json request(
      boost::beast::http::verb method,
      const std::string& path,
      const nlohmann::json& body = nlohmann::json::object()
  ) const;
  // Only the caller decides whether to create a person or change a private preference.
  enum class Choice { Existing, New, Cancel };
  struct Selection {
    Choice choice;
    std::string id;
  };
  Selection pick_person() const;
};

// Enrich a complete local directory without changing any Git or sharing settings.
void add_access(
    const Project& project,
    nlohmann::json& data,
    const std::string& selected,
    bool offline
);

} // namespace holder::cli::people
