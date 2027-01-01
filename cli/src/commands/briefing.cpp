#include "commands/Commands.h"

#include "commands/MilestoneDateTime.h"
#include "commands/Support.h"

#include <iostream>
#include <string>

namespace holder::cli {
namespace {

using Json = nlohmann::json;
using Verb = boost::beast::http::verb;

constexpr const char* usage =
    "Usage:\n"
    "  holderctl briefing --find TEXT [--cursor TOKEN] [--limit N] [--json]\n"
    "  holderctl briefing --person ID [--as-me] [--limit N] [--json]\n"
    "      [--since TIME --as-of TIME --until TIME]\n"
    "Search names, aliases and linked cards in the current project. Check the sources\n"
    "before choosing an ID. --as-me narrows meetings and promises to the two of you.\n"
    "The default window covers the last 30 days and the next 7 days. Supply all three\n"
    "RFC 3339 times with offsets to change it. Open promises have no time cutoff.\n"
    "The limit applies to each section (1 to 20) or a page of people (1 to 100).\n";

struct Options {
  std::string find, person, cursor, limit, since, as_of, until;
  bool as_me = false;
  bool json = false;
};

[[noreturn]] void invalid_usage() { throw CliError("invalid_usage", usage, {}, "", 2); }

Options parse(int argc, char* argv[]) {
  Options options;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto take = [&](std::string& value) {
      if (!value.empty() || ++i >= argc) invalid_usage();
      value = argv[i];
      if (value.empty() || value.starts_with("--")) invalid_usage();
    };
    if (arg == "--json")
      options.json = true;
    else if (arg == "--as-me")
      options.as_me = true;
    else if (arg == "--find")
      take(options.find);
    else if (arg == "--person")
      take(options.person);
    else if (arg == "--cursor")
      take(options.cursor);
    else if (arg == "--limit")
      take(options.limit);
    else if (arg == "--since")
      take(options.since);
    else if (arg == "--as-of")
      take(options.as_of);
    else if (arg == "--until")
      take(options.until);
    else
      invalid_usage();
  }
  if (options.find.empty() == options.person.empty()) invalid_usage();
  const bool any_time = !options.since.empty() || !options.as_of.empty() || !options.until.empty();
  if (!options.find.empty()) {
    if (any_time || options.as_me) invalid_usage();
  } else {
    if (!options.cursor.empty()) invalid_usage();
    if (any_time) {
      if (options.since.empty() || options.as_of.empty() || options.until.empty()) invalid_usage();
    } else {
      const auto now = now_epoch_seconds();
      constexpr long long day = 24 * 60 * 60;
      options.since = format_milestone_when(now - 30 * day, false);
      options.as_of = format_milestone_when(now, false);
      options.until = format_milestone_when(now + 7 * day, false);
    }
  }
  return options;
}

std::string text(const Json& item, const char* key) { return printable(json_string(item, key)); }

void print_matches(const Json& page) {
  for (const auto& hit : page.at("items")) {
    const auto& match = hit.at("matched_name");
    const auto name = text(hit, "preferred_name");
    std::cout << (name.empty() ? "(unnamed)" : name) << "  " << text(hit, "identity_id") << '\n';
    if (!match.is_null())
      std::cout << "  Matched " << text(match, "name") << "  claim " << text(match, "claim_id")
                << '\n';
    for (const auto& card : hit.at("cards")) {
      std::cout << "  " << text(card, "title") << "  card " << text(card, "card_id") << '\n';
      std::cout << "    ";
      for (const auto& role : card.at("roles"))
        std::cout << printable(role.get<std::string>()) << "  ";
      if (card.at("role_count").get<std::size_t>() > card.at("roles").size())
        std::cout << "(more roles)  ";
      std::cout << text(card, "excerpt") << '\n';
    }
    if (hit.at("matching_card_count").get<std::size_t>() > hit.at("cards").size())
      std::cout << "  More matching cards are available for this person.\n";
  }
  if (page.at("items").empty())
    std::cout << "No matching people in this project.\n";
  else
    std::cout << "To catch up, use holderctl briefing --person ID\n";
  if (!page.at("next_cursor").is_null())
    std::cout << "For the next page, repeat the search with --cursor " << text(page, "next_cursor")
              << '\n';
}

void print_briefing(const Json& report) {
  const bool paired = !report.at("viewer_id").is_null();
  if (paired)
    std::cout << "Meetings and promises with you  " << text(report, "viewer_id") << '\n';
  else
    std::cout << "Meetings and promises with anyone in this project\n";

  bool empty = true;
  const auto milestones = [&](const std::string& section, const char* heading, bool meeting) {
    for (const auto& item : report.at(section)) {
      empty = false;
      std::cout << heading;
      auto description = text(item, "description");
      if (!meeting && description.empty()) {
        description = text(item, "kind");
        if (description.empty()) description = "(no description)";
      }
      if (!description.empty()) std::cout << "  " << description;
      if (item.at("dates").empty()) std::cout << "  (undated)";
      // One milestone can carry several dates. Keep their roles and precision intact.
      for (const auto& date : item.at("dates"))
        std::cout << "  " << text(date, "role") << ' '
                  << text(date, date.contains("date") ? "date" : "datetime");
      std::cout << "\n  card " << text(item, "card_id") << "  milestone "
                << text(item, "milestone_id") << '\n';
    }
  };
  milestones("promised_to", paired ? "I owe them" : "Promised to them", false);
  milestones("responsible", paired ? "They owe me" : "They are responsible", false);
  const auto meetings = [&](const std::string& section, const char* heading) {
    milestones(section + "_days", heading, true);
    milestones(section + "_instants", heading, true);
  };
  meetings("upcoming", "Upcoming meeting");
  meetings("unconfirmed", "Unconfirmed meeting");
  meetings("recorded", "Recorded meeting");
  for (const auto& card : report.at("recent_cards")) {
    empty = false;
    std::cout << "Card  " << text(card, "role") << "  " << text(card, "title") << "  "
              << text(card, "card_id") << '\n';
  }
  for (const auto& resource : report.at("recent_resources")) {
    empty = false;
    std::cout << "Resource  " << text(resource, "role") << "  " << text(resource, "label") << "  "
              << text(resource, "resource_id") << "  claim " << text(resource, "claim_id") << '\n';
  }
  if (empty) std::cout << "No matching sources or open commitments.\n";
  if (!report.at("more").empty()) {
    std::cout << "More results in";
    for (const auto& section : report.at("more"))
      std::cout << "  " << printable(section.get<std::string>());
    std::cout << '\n';
  }
}

} // namespace

int command_briefing(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc == 3 && (std::string(argv[2]) == "--help" || std::string(argv[2]) == "-h")) {
    std::cout << usage;
    return 0;
  }
  const auto options = parse(argc, argv);
  const auto project = url_encode_component(read_current_project_id(paths));
  const auto base = "/projects/" + project;
  std::string target;
  std::string person;
  if (!options.find.empty()) {
    target = "/search/identities?project_id=" + project +
             "&q=" + url_encode_component(options.find);
    if (!options.cursor.empty()) target += "&cursor=" + url_encode_component(options.cursor);
  } else {
    person = base + "/identities/" + url_encode_component(options.person);
    target = person + "/briefing?since=" + url_encode_component(options.since) +
             "&as_of=" + url_encode_component(options.as_of) +
             "&until=" + url_encode_component(options.until);
    if (options.as_me) {
      const auto me = card_api_request(paths, Verb::get, base + "/my-identity").at("data");
      if (me.at("identity_id").is_null())
        throw CliError("identity_unavailable", "Use holderctl me choose first or omit --as-me.");
      if (!me.at("available").get<bool>())
        throw CliError(
            "identity_unavailable",
            "Your person is still syncing. Wait or omit --as-me."
        );
      target += "&viewer_id=" + url_encode_component(json_string(me, "identity_id"));
    }
  }

  if (!options.limit.empty()) target += "&limit=" + url_encode_component(options.limit);
  const auto result = card_api_request(paths, Verb::get, target);
  if (options.json) {
    std::cout << result.dump() << '\n';
  } else if (person.empty()) {
    print_matches(result.at("data"));
  } else {
    const auto record = card_api_request(paths, Verb::get, person).at("data");
    std::cout << "Briefing for " << identity_label(paths, base, record) << "\nProject "
              << text(result.at("data"), "project_id") << "\nFrom " << printable(options.since)
              << "  as of " << printable(options.as_of) << "  through " << printable(options.until)
              << '\n';
    print_briefing(result.at("data"));
  }
  return 0;
}

} // namespace holder::cli
