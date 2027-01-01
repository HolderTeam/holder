#include "commands/Commands.h"

#include "commands/MilestoneDateTime.h"
#include "commands/Support.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace holder::cli {
namespace {

using Json = nlohmann::json;

constexpr const char* usage =
    "Usage: holderctl contributors [--all | [--limit N] [--cursor TOKEN]] [--json]\n"
    "Group commits by person in the current project. By default, read the first 200 commits.\n"
    "Use --limit (1 to 200) or --cursor for one page, or --all for totals across all pages.\n"
    "Use holderctl history --person ID to inspect a person's changes.\n"
    "Use holderctl contributors review COMMIT to inspect an exact author pair.\n"
    "Use holderctl contributors review --help for link, correct, withdraw and claim.\n";

[[noreturn]] void invalid_usage() { throw CliError("invalid_usage", usage, {}, "", 2); }

using Pair = std::pair<std::string, std::string>;

Pair author_key(const Json& author) {
  return {json_string(author, "name"), json_string(author, "email")};
}

// Only merge totals that Core has already attributed at each commit's author time.
// Keep the first example seen in walk order. One pair can occur under several people.
class Directory {
 public:
  void include(const Json& page) {
    for (const auto& row : page.at("items")) {
      const auto& authors = row.at("authors");
      const auto id = json_string(row, "identity_id");
      const auto key = std::make_tuple(
          json_string(row, "state"),
          id,
          id.empty() ? author_key(authors.at(0)) : Pair{}
      );
      auto [it, inserted] = groups_.try_emplace(key);
      auto& group = it->second;
      if (inserted) {
        group.index = items.size();
        items.push_back(row);
        for (std::size_t i = 0; i < authors.size(); ++i)
          group.pairs.emplace(author_key(authors.at(i)), i);
        continue;
      }
      auto& total = items.at(group.index);
      add_count(total, row);
      total["first_authored_at"] =
          std::min(total.at("first_authored_at"), row.at("first_authored_at"));
      total["last_authored_at"] =
          std::max(total.at("last_authored_at"), row.at("last_authored_at"));
      auto& pairs = total.at("authors");
      for (const auto& author : authors) {
        auto [position, added] = group.pairs.emplace(author_key(author), pairs.size());
        if (added)
          pairs.push_back(author);
        else
          add_count(pairs.at(position->second), author);
      }
    }
  }

  Json items = Json::array();

 private:
  struct Group {
    std::size_t index = 0;
    std::map<Pair, std::size_t> pairs;
  };
  std::map<std::tuple<std::string, std::string, Pair>, Group> groups_;

  static void add_count(Json& total, const Json& part) {
    total["commit_count"] = total.at("commit_count").get<long long>() +
                            part.at("commit_count").get<long long>();
  }
};

std::string time_label(const Json& when) {
  try {
    return format_milestone_when(when.get<long long>(), false);
  } catch (const std::invalid_argument&) {
    return when.dump();
  }
}

void print_directory(const Json& page, bool continued) {
  const auto& next = page.at("next_cursor");
  if (continued || !next.is_null())
    std::cout << "Counts and dates cover this page only. Use --all for project totals.\n";
  if (page.at("items").empty()) std::cout << "No commits in this project.\n";
  for (const auto& item : page.at("items")) {
    const auto state = json_string(item, "state");
    if (state == "resolved") {
      const auto name = printable(json_string(item, "display_name"));
      std::cout << (name.empty() ? "(unnamed)" : name) << "  "
                << printable(json_string(item, "identity_id"));
    } else if (state == "ambiguous") {
      std::cout << "Competing claims";
    } else if (state == "fallback") {
      std::cout << "Anonymous saves (Holder fallback)";
    } else if (state == "invalid") {
      std::cout << "Invalid Git author";
    } else {
      std::cout << "Unidentified author";
    }
    const auto count = item.at("commit_count").get<long long>();
    std::cout << "  " << count << (count == 1 ? " commit" : " commits") << "  "
              << time_label(item.at("first_authored_at"));
    if (item.at("last_authored_at") != item.at("first_authored_at"))
      std::cout << " to " << time_label(item.at("last_authored_at"));
    std::cout << '\n';
    for (const auto& author : item.at("authors")) {
      const auto [name, email] = author_key(author);
      std::cout << "  " << printable(name) << " <" << printable(email) << ">  "
                << author.at("commit_count") << "  example "
                << printable(json_string(author, "example_oid")) << '\n';
    }
  }
  if (!next.is_null())
    std::cout << "Next page: holderctl contributors --cursor " << printable(next.get<std::string>())
              << '\n';
}

} // namespace

int command_contributors(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc > 2 && !std::string_view(argv[2]).starts_with("-"))
    return command_contributor_review(paths, argc, argv);
  bool json = false;
  bool all = false;
  std::string limit, cursor;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::cout << usage;
      return 0;
    }
    if (arg == "--all")
      all = true;
    else if (arg == "--json")
      json = true;
    else if (arg == "--limit" || arg == "--cursor") {
      auto& value = arg == "--limit" ? limit : cursor;
      if (!value.empty() || ++i >= argc) invalid_usage();
      value = argv[i];
      if (value.empty() || value.starts_with("--")) invalid_usage();
    } else
      invalid_usage();
  }
  if (all && (!limit.empty() || !cursor.empty())) invalid_usage();
  const auto base = "/projects/" + url_encode_component(read_current_project_id(paths)) +
                    "/git-contributors";
  const auto read_page = [&](const std::string& token) {
    auto target = base;
    if (!limit.empty()) target += "?limit=" + url_encode_component(limit);
    if (!token.empty())
      target += std::string(limit.empty() ? "?" : "&") + "cursor=" + url_encode_component(token);
    return card_api_request(paths, boost::beast::http::verb::get, target);
  };
  auto result = read_page(cursor);
  auto& data = result.at("data");
  if (all && !data.at("next_cursor").is_null()) {
    Directory directory;
    directory.include(data);
    auto next = json_string(data, "next_cursor");
    while (!next.empty()) {
      const auto page = read_page(next).at("data");
      if (page.at("head_oid") != data.at("head_oid"))
        throw CliError("conflict", "Git history changed. Restart the contributor listing.");
      directory.include(page);
      next = json_string(page, "next_cursor");
    }
    data["items"] = std::move(directory.items);
    data["next_cursor"] = nullptr;
  }
  if (json)
    std::cout << result.dump(2) << '\n';
  else
    print_directory(data, !cursor.empty());
  return 0;
}

} // namespace holder::cli
