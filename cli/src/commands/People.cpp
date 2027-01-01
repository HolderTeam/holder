#include "commands/People.h"

#include <iostream>

namespace holder::cli::people {

std::string ask(const std::string& prompt) {
  std::cout << prompt << std::flush;
  std::string answer;
  if (!std::getline(std::cin, answer)) return {};
  return trim_ascii_whitespace(answer);
}

bool confirm(const std::string& prompt) {
  return ask(prompt + " Type yes to confirm, or press Return to cancel. ") == "yes";
}

Project::Project(const holder::core::Paths& locations, const std::string& project_id)
    : paths(locations),
      base("/projects/" + url_encode_component(project_id)) {}

nlohmann::json Project::request(
    boost::beast::http::verb method,
    const std::string& path,
    const nlohmann::json& body
) const {
  return card_api_request(paths, method, base + path, body).at("data");
}

Project::Selection Project::pick_person() const {
  std::string cursor;
  for (;;) {
    const auto page = request(boost::beast::http::verb::get, "/identities?limit=10" + cursor);
    const auto& people = page.at("items");
    for (std::size_t i = 0; i < people.size(); ++i)
      std::cout << i + 1 << "  " << identity_label(paths, base, people.at(i)) << '\n';
    const auto next = json_string(page, "next_cursor");
    std::string prompt = people.empty() ? "" : "Enter a number, ";
    prompt += "'new' to create a person, ";
    if (!next.empty()) prompt += "'more' for the next page, ";
    for (;;) {
      const auto answer = ask(prompt + "or Return to cancel: ");
      if (answer.empty()) return {Choice::Cancel, {}};
      if (answer == "new") return {Choice::New, {}};
      if (!next.empty() && answer == "more") break;
      // Numbers apply only to this page. Names are never keys.
      for (std::size_t i = 0; i < people.size(); ++i)
        if (answer == std::to_string(i + 1))
          return {Choice::Existing, json_string(people.at(i), "identity_id")};
      std::cout << "Please choose from this page.\n";
    }
    cursor = "&cursor=" + url_encode_component(next);
  }
}

} // namespace holder::cli::people
