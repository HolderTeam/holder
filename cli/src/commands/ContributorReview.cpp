#include "commands/Commands.h"

#include "commands/MilestoneDateTime.h"
#include "commands/People.h"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <string_view>

namespace holder::cli {
namespace {

using Json = nlohmann::json;
using Verb = boost::beast::http::verb;
using Time = long long;
using Pair = std::pair<std::string, std::string>;

constexpr auto usage =
    "Usage:\n"
    "  holderctl contributors review COMMIT... [--json]\n"
    "  holderctl contributors claim CLAIM [--json]\n"
    "  holderctl contributors link COMMIT... [options]\n"
    "  holderctl contributors correct CLAIM [options]\n"
    "  holderctl contributors withdraw CLAIM [--json]\n"
    "Use full example commit IDs from holderctl contributors. Each selects one exact author pair.\n"
    "  --person ID | --new    Credit a project person or create one using the first recorded name.\n"
    "                         Omit to choose by number. A date-only correction keeps the person.\n"
    "  --from TIME            Inclusive start, in Unix seconds or RFC 3339 with a zone.\n"
    "  --until TIME           Exclusive end. Specifying either bound replaces the whole period.\n"
    "  --all-time             Clear a period. Corrections otherwise keep the existing dates.\n"
    "  --as-me                Cite your chosen person as reviewer on the new assertions.\n"
    "  --source-card ID       Cite this project card as evidence for the new links.\n"
    "  --json                 Read or preview only. Supply --person or --new when choosing.\n"
    "Changes require interactive confirmation. No private choices are changed.\n";

[[noreturn]] void invalid() { throw CliError("invalid_usage", usage, {}, "", 2); }

Time parse_time(const std::string& value) {
  Time seconds = 0;
  const auto end = value.data() + value.size();
  const auto parsed = std::from_chars(value.data(), end, seconds);
  if (parsed.ec == std::errc{} && parsed.ptr == end) return seconds;
  try {
    const auto when = parse_milestone_when(value);
    if (when.kind == MilestoneWhenKind::Timed && value.find('.') == std::string::npos)
      return when.epoch_seconds;
  } catch (const std::invalid_argument&) {
  }
  throw CliError("invalid_time", "Use Unix seconds or a whole-second RFC 3339 time with a zone.");
}

struct Options {
  std::string action;
  std::vector<std::string> ids;
  std::string person;
  std::string source;
  bool create = false;
  bool as_me = false;
  bool json = false;
  bool change_dates = false;
  Json validity = nullptr;
};

Options options(int argc, char* argv[]) {
  Options opt;
  opt.action = argv[2];
  const bool assigns = opt.action == "link" || opt.action == "correct";
  const bool commits = opt.action == "link" || opt.action == "review";
  if (!assigns && !commits && opt.action != "withdraw" && opt.action != "claim") invalid();
  std::optional<Time> from, until;
  bool all_time = false;
  std::set<std::string> seen;
  for (int i = 3; i < argc; ++i) {
    const std::string arg = argv[i];
    if (!arg.starts_with("-")) {
      if (arg.empty()) invalid();
      opt.ids.push_back(arg);
      continue;
    }
    if (!seen.insert(arg).second) invalid();
    if (arg == "--json")
      opt.json = true;
    else if (!assigns)
      invalid();
    else if (arg == "--new")
      opt.create = true;
    else if (arg == "--as-me")
      opt.as_me = true;
    else if (arg == "--all-time")
      all_time = true;
    else {
      if (++i >= argc) invalid();
      const std::string value = argv[i];
      if (value.empty() || value.starts_with("--")) invalid();
      if (arg == "--from")
        from = parse_time(value);
      else if (arg == "--until")
        until = parse_time(value);
      else if (arg == "--source-card")
        opt.source = value;
      else if (arg == "--person")
        opt.person = value;
      else
        invalid();
    }
  }
  if (opt.ids.empty() || opt.ids.size() > 200 || (!commits && opt.ids.size() != 1) ||
      (all_time && (from || until)) || (opt.create && !opt.person.empty()))
    invalid();
  opt.change_dates = all_time || from || until;
  if (from) {
    if (until &&
        (*until <= *from || (*from < 0 && *until > std::numeric_limits<Time>::max() + *from)))
      throw CliError(
          "invalid_period",
          "The end must follow the start by a representable duration."
      );
    opt.validity = {
        {"kind", "from"},
        {"valid_from", *from},
        {"duration_seconds", until ? Json(*until - *from) : Json(nullptr)}
    };
  } else if (until) {
    opt.validity = {{"kind", "until"}, {"valid_until", *until}};
  }
  return opt;
}

std::string date(Time seconds) {
  try {
    return format_milestone_when(seconds, false) + " (" + std::to_string(seconds) + ")";
  } catch (const std::invalid_argument&) {
    return std::to_string(seconds);
  }
}

struct Period {
  std::optional<Time> from;
  std::optional<Time> until;

  explicit Period(const Json& value) {
    if (value.is_null()) return;
    if (value.at("kind") == "until")
      until = value.at("valid_until").get<Time>();
    else {
      from = value.at("valid_from").get<Time>();
      if (!value.at("duration_seconds").is_null())
        until = *from + value.at("duration_seconds").get<Time>();
    }
  }

  bool contains(Time time) const { return (!from || time >= *from) && (!until || time < *until); }

  bool overlaps(const Period& other) const {
    return !(until && other.from && *until <= *other.from) &&
           !(other.until && from && *other.until <= *from);
  }

  std::string label() const {
    if (!from && !until) return "all times";
    return (from ? "from " + date(*from) + " inclusive" : "") +
           (until ? std::string(from ? " " : "") + "until " + date(*until) + " exclusive" : "");
  }
};

std::string key(const Pair& pair) { return pair.first + " <" + pair.second + ">"; }

Pair author(const Json& commit) {
  return {json_string(commit, "name"), json_string(commit, "email")};
}

std::string subject(const Json& claim) { return json_string(claim.at("subject"), "object_id"); }

Pair claimed_pair(const Json& claim) {
  const auto pair = json_string(claim.at("value"), "text");
  const auto split = pair.find(" <");
  if (claim.at("property") != "git_author" || split == std::string::npos || !pair.ends_with('>'))
    throw CliError("invalid_claim", "Choose a Git author claim in this project.");
  return {pair.substr(0, split), pair.substr(split + 2, pair.size() - split - 3)};
}

struct Evidence {
  Json claims = Json::array();
  Json commits = Json::array();
};

struct Review : people::Project {
  using people::Project::Project;
  std::map<Pair, Evidence> evidence;
  std::vector<Pair> order;
  Json labels = Json::object();

  std::string label(const std::string& id) {
    if (!labels.contains(id)) {
      const auto person = request(Verb::get, "/identities/" + url_encode_component(id));
      labels[id] = identity_label(paths, base, person);
    }
    return labels.at(id).get<std::string>();
  }

  // An old citation is still useful when a referenced person hasn't arrived here.
  std::string cited_person(const std::string& id) {
    try {
      return label(id);
    } catch (const CliError& error) {
      if (error.code() != "not_found") throw;
      return printable(id) + " (unavailable)";
    }
  }

  Json head() const { return request(Verb::get, "/git-contributors?limit=1").at("head_oid"); }

  template <class F> void pages(const std::string& route, F visit) const {
    std::string cursor;
    do {
      const auto page = request(Verb::get, route + cursor);
      if (!visit(page.at("items"))) break;
      const auto next = json_string(page, "next_cursor");
      if (next.empty()) break;
      cursor = "&cursor=" + url_encode_component(next);
    } while (true);
  }

  // Select by full commit ID, never the displayed name or an abbreviated address.
  // Retain only the chosen pairs during the complete history walk.
  void select(const std::vector<std::string>& ids) {
    std::map<std::string, Pair> found;
    const std::set<std::string> wanted(ids.begin(), ids.end());
    pages("/git-authors?limit=200", [&](const Json& commits) {
      for (const auto& commit : commits) {
        const auto oid = json_string(commit, "oid");
        if (wanted.contains(oid)) found.emplace(oid, author(commit));
      }
      return found.size() < wanted.size();
    });
    if (found.size() != wanted.size())
      throw CliError("not_found", "Use full example commit IDs from this project's contributors.");
    for (const auto& id : ids) {
      const auto& pair = found.at(id);
      if (evidence.try_emplace(pair).second) order.push_back(pair);
    }
  }

  void collect() {
    pages("/git-authors?limit=200", [&](const Json& commits) {
      for (const auto& commit : commits) {
        const auto it = evidence.find(author(commit));
        if (it != evidence.end())
          it->second.commits.push_back(
              {{"oid", commit.at("oid")}, {"authored_at", commit.at("authored_at")}}
          );
      }
      return true;
    });
    pages("/git-authors/claims?limit=1000", [&](const Json& claims) {
      for (const auto& claim : claims) {
        const auto it = evidence.find(claimed_pair(claim));
        if (it != evidence.end()) it->second.claims.push_back(claim);
      }
      return true;
    });
  }

  // The daemon resolves the recorded evidence. Within an interval between
  // claim boundaries its answer is constant, even across many thousands of saves.
  Json describe(const Pair& pair, const Json& proposal, bool& disagreement) {
    auto& row = evidence.at(pair);
    const bool changing = !proposal.is_null();
    const bool adding = changing && proposal.at("action") != "withdraw";
    const auto replacing = json_string(proposal, "previous_claim_id");
    const auto target = json_string(proposal, "identity_id");
    const Period proposed(adding ? proposal.at("validity") : Json(nullptr));
    std::set<Time> bounds;
    std::map<std::string, std::string> subjects;
    Json overlaps = Json::array();
    for (const auto& claim : row.claims) {
      const auto id = json_string(claim, "claim_id");
      const auto person = subject(claim);
      subjects.emplace(id, person);
      label(person);
      if (!claim.at("asserted_by").is_null()) cited_person(json_string(claim, "asserted_by"));
      const Period period(claim.at("validity"));
      if (period.from) bounds.insert(*period.from);
      if (period.until) bounds.insert(*period.until);
      if (adding && id != replacing && proposed.overlaps(period)) {
        const bool competing = person != target;
        disagreement |= competing;
        overlaps.push_back({{"claim_id", id}, {"disagreement", competing}});
      }
    }
    std::map<std::optional<Time>, Json> resolved;
    std::size_t affected = 0;
    for (auto& commit : row.commits) {
      const auto time = commit.at("authored_at").get<Time>();
      const auto end = bounds.upper_bound(time);
      const auto interval = end == bounds.end() ? std::optional<Time>{} : std::optional<Time>{*end};
      auto [entry, inserted] = resolved.try_emplace(interval);
      if (inserted) {
        entry->second = request(
            Verb::get,
            "/git-authors/resolve?name=" + url_encode_component(pair.first) + "&email=" +
                url_encode_component(pair.second) + "&authored_at=" + std::to_string(time)
        );
      }
      const auto& current = entry->second;
      commit["attribution"] = current;
      if (!changing) continue;
      if (current.at("reason") == "holder_fallback" || current.at("reason") == "invalid_author")
        throw CliError("invalid_author", "Anonymous and incomplete Git authors cannot be linked.");
      std::set<std::string> remaining;
      bool removed = false;
      for (const auto& id : current.at("claim_ids")) {
        const auto value = id.get<std::string>();
        if (!subjects.contains(value))
          throw CliError("conflict", "Author claims changed. Review the commits again.");
        if (value == replacing)
          removed = true;
        else
          remaining.insert(subjects.at(value));
      }
      const bool added = adding && proposed.contains(time);
      if (!removed && !added) continue;
      ++affected;
      if (added) remaining.insert(target); // Empty ID stands for the proposed new person.
      Json after = {
          {"state",
           remaining.empty()       ? "unknown"
           : remaining.size() == 1 ? "resolved"
                                   : "ambiguous"},
          {"identity_id", nullptr}
      };
      if (remaining.size() == 1) {
        if (remaining.begin()->empty())
          after["new_name"] = proposal.at("new_name");
        else
          after["identity_id"] = *remaining.begin();
      }
      commit["after"] = std::move(after);
    }
    return {
        {"name", pair.first},
        {"email", pair.second},
        {"claims", std::move(row.claims)},
        {"commits", std::move(row.commits)},
        {"overlaps", std::move(overlaps)},
        {"affected_count", affected}
    };
  }

  std::string reviewer() const {
    const auto me = request(Verb::get, "/my-identity");
    if (!me.at("available").get<bool>())
      throw CliError(
          "identity_unavailable",
          "Choose a person with holderctl me choose or omit --as-me."
      );
    return json_string(me, "identity_id");
  }

  Json propose(const Options& opt, const Json& head_oid, const Json& previous) {
    Json change = {
        {"action", opt.action},
        {"expected_head_oid", head_oid},
        {"authors", Json::array()}
    };
    for (const auto& pair : order) {
      if (printable(key(pair)) != key(pair))
        throw CliError("invalid_author", "This author contains control characters.");
      Json ids = Json::array();
      for (const auto& claim : evidence.at(pair).claims)
        ids.push_back(claim.at("claim_id"));
      change["authors"].push_back(
          {{"name", pair.first}, {"email", pair.second}, {"expected_claim_ids", ids}}
      );
    }
    if (!previous.is_null()) {
      if (previous.at("withdrawn").get<bool>())
        throw CliError("conflict", "That claim has already been withdrawn.");
      const auto& live = evidence.at(order.front()).claims;
      if (std::find(live.begin(), live.end(), previous) == live.end())
        throw CliError("conflict", "The claim changed. Review it again.");
      change["previous_claim_id"] = previous.at("claim_id");
    }
    if (opt.action == "withdraw") return change;
    change["validity"] = opt.action == "correct" && !opt.change_dates ? previous.at("validity")
                                                                      : opt.validity;
    auto person = opt.person;
    if (person.empty() && !opt.create) {
      if (opt.action == "correct" && opt.change_dates)
        person = subject(previous);
      else {
        if (opt.json) invalid();
        std::cout << "Choose a person to credit for\n";
        for (const auto& pair : order)
          std::cout << "  " << printable(key(pair)) << '\n';
        auto picked = pick_person();
        if (picked.choice == Choice::Cancel) return nullptr;
        person = picked.id;
      }
    }
    if (person.empty())
      change["new_name"] = order.front().first;
    else {
      label(person);
      change["identity_id"] = person;
    }
    if (opt.as_me) {
      const auto id = reviewer();
      label(id);
      change["asserted_by"] = id;
    }
    if (!opt.source.empty())
      change["source"] = {{"object_type", "card"}, {"object_id", opt.source}};
    return change;
  }

  void print_claim(const Json& claim) {
    std::cout << "  " << (claim.at("withdrawn").get<bool>() ? "Withdrawn claim " : "Claim ")
              << printable(json_string(claim, "claim_id")) << "  "
              << date(claim.at("recorded_at").get<Time>()) << "\n    "
              << printable(key(claimed_pair(claim))) << "  " << cited_person(subject(claim)) << "  "
              << Period(claim.at("validity")).label() << '\n';
    if (!claim.at("asserted_by").is_null())
      std::cout << "    Asserted by " << cited_person(json_string(claim, "asserted_by")) << '\n';
    if (!claim.at("source").is_null()) {
      const auto& source = claim.at("source");
      std::cout << "    Source " << printable(json_string(source, "object_type")) << "  "
                << printable(json_string(source, "object_id")) << '\n';
    }
    if (!claim.at("corrects").is_null())
      std::cout << "    Corrects " << printable(json_string(claim, "corrects")) << '\n';
  }

  std::string attribution(const Json& value) {
    if (value.contains("new_name"))
      return "new person " + printable(json_string(value, "new_name"));
    if (value.at("state") == "resolved") return label(json_string(value, "identity_id"));
    if (value.at("state") == "unknown") {
      const auto reason = json_string(value, "reason");
      if (reason == "holder_fallback") return "anonymous (Holder fallback)";
      if (reason == "invalid_author") return "incomplete author";
      return "unknown";
    }
    return "ambiguous";
  }

  void print(const Json& rows, const Json& change) {
    for (const auto& row : rows) {
      const auto count = row.at("commits").size();
      std::cout << printable(key(author(row))) << "  " << count
                << (count == 1 ? " commit\n" : " commits\n");
      for (const auto& claim : row.at("claims"))
        print_claim(claim);
      for (const auto& overlap : row.at("overlaps")) {
        std::cout
            << (overlap.at("disagreement").get<bool>()
                    ? "  Disagreement with another person. Overlap can make saves ambiguous. Claim "
                    : "  Overlap with a claim for the same person ")
            << printable(json_string(overlap, "claim_id")) << '\n';
      }
      for (const auto& commit : row.at("commits")) {
        std::cout << "  " << printable(json_string(commit, "oid")) << "  "
                  << date(commit.at("authored_at").get<Time>()) << "  "
                  << attribution(commit.at("attribution"));
        for (const auto& id : commit.at("attribution").at("claim_ids"))
          std::cout << "  [" << printable(id.get<std::string>()) << ']';
        if (commit.contains("after")) std::cout << " -> " << attribution(commit.at("after"));
        std::cout << '\n';
      }
      if (!change.is_null())
        std::cout << "  Affected commits: " << row.at("affected_count") << '\n';
    }
    if (change.is_null()) return;
    if (change.contains("previous_claim_id"))
      std::cout << "Withdraw claim " << printable(json_string(change, "previous_claim_id"))
                << ". The original evidence remains in the project.\n";
    if (change.at("action") == "withdraw") return;
    if (change.contains("new_name"))
      std::cout << "Create a shared person with preferred name "
                << printable(json_string(change, "new_name")) << ".\n";
    else
      std::cout << "Credit " << label(json_string(change, "identity_id")) << ".\n";
    std::cout << "Share these exact Git names and addresses for "
              << Period(change.at("validity")).label()
              << ", including later imports with matching dates.\n";
    if (change.contains("asserted_by"))
      std::cout << "Cite reviewer " << label(json_string(change, "asserted_by")) << '\n';
    if (change.contains("source"))
      std::cout << "Cite card " << printable(json_string(change.at("source"), "object_id")) << '\n';
  }
};

} // namespace

int command_contributor_review(const holder::core::Paths& paths, int argc, char* argv[]) {
  for (int i = 3; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--help" || std::string_view(argv[i]) == "-h") {
      std::cout << usage;
      return 0;
    }
  }
  const auto opt = options(argc, argv);
  const auto id = read_current_project_id(paths);
  Review project(paths, id);
  Json previous;
  if (opt.action == "claim" || opt.action == "correct" || opt.action == "withdraw") {
    previous = project.request(Verb::get, "/claims/" + url_encode_component(opt.ids.front()));
    const auto pair = claimed_pair(previous);
    if (opt.action == "claim") {
      if (opt.json)
        std::cout << Json{{"ok", true}, {"data", previous}}.dump(2) << '\n';
      else
        project.print_claim(previous);
      return 0;
    }
    project.order.push_back(pair);
    project.evidence.try_emplace(pair);
  }
  const auto head = project.head();
  if (previous.is_null()) project.select(opt.ids);
  project.collect();
  if (!opt.json)
    std::cout << "Project " << printable(json_string(project.request(Verb::get, ""), "name"))
              << "  " << printable(id) << '\n';
  Json change;
  if (opt.action != "review") {
    change = project.propose(opt, head, previous);
    if (change.is_null()) return 0;
  }
  Json rows = Json::array();
  bool disagreement = false;
  for (const auto& pair : project.order)
    rows.push_back(project.describe(pair, change, disagreement));
  if (project.head() != head)
    throw CliError("conflict", "Git history changed. Review the commits again.");
  if (opt.json) {
    Json data = {
        {"project_id", id},
        {"head_oid", head},
        {"authors", std::move(rows)},
        {"people", project.labels},
        {"proposal", change},
        {"disagreement", disagreement}
    };
    std::cout << Json{{"ok", true}, {"data", std::move(data)}}.dump(2) << '\n';
    return 0;
  }
  project.print(rows, change);
  if (change.is_null()) return 0;
  if (disagreement) {
    if (people::ask("Type overlap to share conflicting evidence, or press Return to cancel. ") !=
        "overlap")
      return 0;
  } else if (!people::confirm("Share this change with the project?"))
    return 0;
  if (opt.as_me && project.reviewer() != json_string(change, "asserted_by"))
    throw CliError("conflict", "Your choice of reviewer changed. Review the change again.");
  const auto result = project.request(Verb::post, "/git-authors/review", change);
  for (const auto& claim : result.at("changes")) {
    if (claim.at("property") == "known_as") {
      const auto created = subject(claim);
      project.labels[created] = printable(json_string(claim.at("value"), "text")) + "  " +
                                printable(created);
      std::cout << "Created person " << printable(created) << '\n';
    } else
      project.print_claim(claim);
  }
  return 0;
}

} // namespace holder::cli
