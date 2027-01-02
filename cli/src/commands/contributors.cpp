#include "commands/Commands.h"

#include "commands/MilestoneDateTime.h"
#include "commands/People.h"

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
    "       holderctl contributors access [--person ID] [--offline] [--json]\n"
    "Access reads all local commits and checks GitHub unless --offline. It changes no permissions.\n"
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

void print_record(const Json& row) {
  const auto kind = json_string(row, "kind");
  std::cout << "  github.com  " << (kind == "device" ? "recorded login " : "")
            << printable(json_string(row, "login"));
  if (!row.at("account_id").is_null()) std::cout << "  account " << row.at("account_id");
  if (kind == "member") {
    std::cout << (row.at("owner").get<bool>() ? "  owner" : "  direct member");
    const auto& push = row.at("can_push");
    std::cout
        << (push.is_null()     ? ", push permission unknown"
            : push.get<bool>() ? ", can push"
                               : ", cannot push");
  } else if (kind == "invitation") {
    std::cout << (row.at("expired").get<bool>() ? "  expired invitation " : "  pending invitation ")
              << row.at("invitation_id");
  } else {
    std::cout << "  approved device " << printable(json_string(row, "device_name", "(unnamed)"))
              << "  key " << row.at("deploy_key_id");
    if (row.at("account_can_push") == false) std::cout << "  key remains, account cannot push";
  }
  if (row.value("competing_claims", false)) std::cout << "  competing account claims";
  std::cout << '\n';
}

void print_access_source(const Json& access) {
  const auto status = json_string(access, "status");
  if (status == "checked") {
    std::cout
        << "GitHub (github.com)  " << printable(json_string(access, "repository")) << "  checked "
        << time_label(access.at("checked_at")) << '\n'
        << "Direct members, invitations and Holder device keys. Organization access may be absent.\n";
  } else if (status == "offline") {
    std::cout << "Offline. Membership, invitations and device access were not checked.\n";
  } else if (status == "unsupported") {
    std::cout << "Sharing lookup unsupported for this project or daemon. Current access unknown.\n";
  } else {
    std::cout << "GitHub sharing unavailable. Current access unknown.";
    if (access.contains("reason"))
      std::cout << " (" << printable(json_string(access, "reason")) << ')';
    std::cout << '\n';
  }
  std::cout << "Local attributions give no access and do not verify signatures.\n";
}

void print_associations(const Json& item, bool checked) {
  for (const auto& claim : item.at("git_author_claims"))
    std::cout << "  Git claim " << printable(json_string(claim, "claim_id")) << "  "
              << printable(json_string(claim.at("value"), "text")) << '\n';
  for (const auto& claim : item.at("account_claims")) {
    const auto& value = claim.at("value");
    std::cout << "  Account claim " << printable(json_string(claim, "claim_id")) << "  "
              << printable(json_string(value, "service")) << "  "
              << printable(json_string(value, "host")) << "  "
              << printable(json_string(value, "identifier_type")) << ' '
              << printable(json_string(value, "identifier")) << '\n';
  }
  if (checked && item.at("access").empty())
    std::cout << "  No uniquely linked GitHub entry. Current access unknown.\n";
  for (const auto& record : item.at("access"))
    print_record(record);
  if (item.at("commit_count") != 0)
    std::cout << "  holderctl history --person " << printable(json_string(item, "identity_id"))
              << '\n';
}

void print_directory(const Json& page, bool continued) {
  const bool access = page.contains("access");
  if (access) print_access_source(page.at("access"));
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
    std::cout << "  " << count << (count == 1 ? " commit" : " commits");
    if (count > 0) std::cout << "  " << time_label(item.at("first_authored_at"));
    if (item.at("last_authored_at") != item.at("first_authored_at"))
      std::cout << " to " << time_label(item.at("last_authored_at"));
    std::cout << '\n';
    for (const auto& author : item.at("authors")) {
      const auto [name, email] = author_key(author);
      std::cout << "  " << printable(name) << " <" << printable(email) << ">  "
                << author.at("commit_count") << "  example "
                << printable(json_string(author, "example_oid")) << '\n';
    }
    if (access && state == "resolved")
      print_associations(item, page.at("access").at("status") == "checked");
  }
  if (access) {
    const auto& host = page.at("access");
    if (host.contains("unlinked") && !host.at("unlinked").empty()) {
      std::cout << "GitHub entries without a unique project association:\n";
      for (const auto& entry : host.at("unlinked"))
        print_record(entry);
    }
    std::cout
        << "Inspect a Git claim with holderctl contributors claim CLAIM. Manage access with holderctl github.\n";
  }
  if (!next.is_null())
    std::cout << "Next page: holderctl contributors --cursor " << printable(next.get<std::string>())
              << '\n';
}

} // namespace

int command_contributors(const holder::core::Paths& paths, int argc, char* argv[]) {
  const bool access = argc > 2 && std::string_view(argv[2]) == "access";
  if (!access && argc > 2 && !std::string_view(argv[2]).starts_with("-"))
    return command_contributor_review(paths, argc, argv);
  bool json = false;
  bool all = access;
  bool offline = false;
  std::string limit, cursor, selected;
  for (int i = access ? 3 : 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::cout << usage;
      return 0;
    }
    if (access && arg == "--offline")
      offline = true;
    else if (!access && arg == "--all")
      all = true;
    else if (arg == "--json")
      json = true;
    else if (arg == "--limit" || arg == "--cursor" || (access && arg == "--person")) {
      auto& value = arg == "--limit" ? limit : arg == "--cursor" ? cursor : selected;
      if (!value.empty() || ++i >= argc) invalid_usage();
      value = argv[i];
      if (value.empty() || value.starts_with("--")) invalid_usage();
    } else
      invalid_usage();
  }
  if (all && (!limit.empty() || !cursor.empty())) invalid_usage();
  const people::Project project(paths, read_current_project_id(paths));
  const auto base = project.base + "/git-contributors";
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
  if (access) people::add_access(project, data, selected, offline);
  if (json)
    std::cout << result.dump(2) << '\n';
  else
    print_directory(data, !cursor.empty());
  return 0;
}

} // namespace holder::cli
