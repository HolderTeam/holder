#include "commands/Commands.h"
#include "commands/Interrupt.h"
#include "commands/Support.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace holder::cli {
namespace {

namespace http = boost::beast::http;
using Json = nlohmann::json;
using namespace std::chrono_literals;

constexpr const char* kUsage =
    "Usage:\n"
    "  holderctl github login [--no-browser] [--json]\n"
    "  holderctl github logout [--json]\n"
    "  holderctl github status [--project <id-or-name>] [--json]\n"
    "  holderctl github setup [--project <id-or-name>] [--json]\n"
    "  holderctl github people [--project <id-or-name>] [--json]\n"
    "  holderctl github invite <username> [--project <id-or-name>] [--json]\n"
    "  holderctl github uninvite <username> [--project <id-or-name>] [--json]\n"
    "  holderctl github remove <username> [--project <id-or-name>] [--json]\n"
    "  holderctl github requests [--check] [--project <id-or-name>] [--json]\n"
    "  holderctl github approve <request-number> [--project <id-or-name>] [--json]\n"
    "  holderctl github decline <request-number> [--project <id-or-name>] [--json]\n"
    "  holderctl github add <file>|- [--for <username>] [--project <id-or-name>] [--json]\n"
    "  holderctl github devices [--project <id-or-name>] [--json]\n"
    "  holderctl github remove-device <key-id> [--project <id-or-name>] [--json]\n"
    "  holderctl github auto-approve on|off [--project <id-or-name>] [--json]\n"
    "  holderctl github join [--file <file>] [--project <id-or-name>] [--json]\n"
    "\nManage who can work on a project shared through a GitHub repository.\n"
    "Syncing doesn't need this, whatever host a project is on.\n"
    "Login shows a code to type on github.com, on any device.\n"
    "Setup gives a project a private repository on your account, to share it from.\n"
    "Requests lists the devices asking to join, as last checked; --check looks now.\n"
    "Remove takes away someone's access and their devices', not what they already have.\n"
    "Auto-approve adds the devices of people who can push without asking you.\n"
    "Join accepts the invitation to a project someone shared with you. --file is the project's file\n"
    "that they sent, which says which invitation it is.\n"
    "Add takes a request you were sent, from a file or typed in. --for says whose device it is, so\n"
    "that removing them stops it too.\n"
    "Omit --project to use the selected project (or Home by default).";

struct Options {
  std::string action;
  std::vector<std::string> values;
  std::optional<std::string> project;
  bool json = false;
  bool check = false;
  std::optional<std::string> owner;
  std::optional<std::string> file;
  bool no_browser = false;
};

[[noreturn]] void invalid_usage() { throw CliError("invalid_usage", kUsage, {}, "", 2); }

Options read_options(int argc, char* argv[]) {
  if (argc < 3) invalid_usage();
  Options options;
  options.action = argv[2];
  for (int i = 3; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--json") {
      options.json = true;
    } else if (argument == "--check" && options.action == "requests") {
      options.check = true;
    } else if (argument == "--for" && options.action == "add" && i + 1 < argc && !options.owner) {
      options.owner = argv[++i];
    } else if (argument == "--file" && options.action == "join" && i + 1 < argc && !options.file) {
      options.file = argv[++i];
    } else if (argument == "--no-browser" && options.action == "login") {
      options.no_browser = true;
    } else if (argument == "--project" && i + 1 < argc && !options.project &&
               options.action != "login" && options.action != "logout") {
      options.project = argv[++i];
    } else if (!argument.starts_with("-") || (argument == "-" && options.action == "add")) {
      options.values.push_back(argument);
    } else {
      invalid_usage();
    }
  }
  static const std::map<std::string, std::size_t> kValues{
      {"login", 0},
      {"logout", 0},
      {"status", 0},
      {"setup", 0},
      {"people", 0},
      {"invite", 1},
      {"uninvite", 1},
      {"remove", 1},
      {"requests", 0},
      {"approve", 1},
      {"decline", 1},
      {"add", 1},
      {"devices", 0},
      {"remove-device", 1},
      {"auto-approve", 1},
      {"join", 0},
  };
  const auto expected = kValues.find(options.action);
  if (expected == kValues.end() || options.values.size() != expected->second) invalid_usage();
  if (options.action == "auto-approve" && options.values[0] != "on" && options.values[0] != "off")
    invalid_usage();
  return options;
}

Json request(
    const holder::core::Paths& paths,
    http::verb method,
    const std::string& target,
    const Json& body = Json::object()
) {
  return card_api_request(paths, method, target, body).at("data");
}

std::string project_id_of(
    const holder::core::Paths& paths,
    const std::optional<std::string>& reference
) {
  if (!reference) return read_current_project_id(paths);
  return json_string(
      resolve_project(request(paths, http::verb::get, "/projects"), *reference),
      "project_id"
  );
}

// Text other people chose, such as a device's name, without what a terminal would act on.
std::string printable(const std::string& text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    const auto next = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
    if (byte == 0xC2 && next >= 0x80 && next < 0xA0) {
      out += '?';
      ++i;
    } else {
      out += byte < 0x20 || byte == 0x7F ? '?' : text[i];
    }
  }
  return out;
}

std::string said(const Json& item, const char* key, const std::string& otherwise = "") {
  return printable(json_string(item, key, otherwise));
}

// What each outcome the daemon can give means. One this holderctl doesn't know is shown as it is.
std::string meaning(const std::map<std::string, std::string>& meanings, const std::string& name) {
  const auto found = meanings.find(name);
  return found == meanings.end() ? printable(name) : found->second;
}

int finish(const Options& options, const Json& result, const std::string& text, bool done = true) {
  if (options.json) {
    std::cout << result.dump() << '\n';
  } else {
    (done ? std::cout : std::cerr) << text << '\n';
  }
  return done ? 0 : 1;
}

int login(const holder::core::Paths& paths, const Options& options) {
  const Interrupt interrupt;
  auto attempt = request(paths, http::verb::post, "/github/sign-in");
  const auto target = "/github/sign-in/" +
                      url_encode_component(attempt.at("attempt_id").get<std::string>());
  const auto url = json_string(attempt, "verification_url");
  if (!url.starts_with("https://github.com/")) throw std::runtime_error("Invalid sign-in address.");
  std::cerr << "Open " << printable(url) << " on any device and enter this code:\n\n    "
            << said(attempt, "user_code") << "\n\nWaiting. Press Ctrl+C to cancel.\n";
  if (!options.no_browser) {
    try {
      open_external_uri(url);
    } catch (const std::exception&) {
      // The address and the code are on screen already.
    }
  }
  while (json_string(attempt, "status") == "pending") {
    if (Interrupt::requested()) {
      request(paths, http::verb::delete_, target);
      std::cerr << "Cancelled.\n";
      return 130;
    }
    std::this_thread::sleep_for(500ms);
    attempt = request(paths, http::verb::get, target);
  }
  const bool connected = json_string(attempt, "status") == "connected";
  if (!connected)
    throw CliError(
        "github_sign_in_failed",
        said(attempt, "message", "Signing in to GitHub was cancelled.")
    );
  const auto account = request(paths, http::verb::get, "/github/account");
  const auto& who = account.at("account");
  return finish(
      options,
      account,
      "Signed in as " + (who.is_null() ? "" : said(who, "login")) + "."
  );
}

int status(const holder::core::Paths& paths, const Options& options) {
  const auto account = request(paths, http::verb::get, "/github/account");
  const auto sharing = request(
      paths,
      http::verb::get,
      "/projects/" + url_encode_component(project_id_of(paths, options.project)) + "/github"
  );
  std::string text;
  if (account.at("account").is_null()) {
    text = "Not signed in. Use 'holderctl github login'.";
  } else {
    text = "Signed in as " + said(account.at("account"), "login") + ".";
    if (account.at("needs_sign_in").get<bool>())
      text += " GitHub no longer accepts it: use 'holderctl github login' again.";
  }
  if (sharing.at("repository").is_null()) {
    text += "\nThis project isn't on GitHub.";
  } else {
    text += "\nRepository: " + said(sharing, "repository");
    if (!sharing.at("access").is_null())
      text += "\nYour access: " +
              meaning(
                  {{"admin", "admin"},
                   {"write", "can push; only an admin can manage people"},
                   {"read", "can only read"},
                   {"not_visible",
                    "none that GitHub shows. If the repository is yours, install Holder's GitHub "
                    "App on it."},
                   {"unknown", "unknown"}},
                  json_string(sharing, "access")
              );
    text += std::string("\nAdding devices without asking: ") +
            (sharing.at("automatic_approval").get<bool>() ? "on" : "off");
  }
  return finish(options, {{"account", account}, {"sharing", sharing}}, text);
}

int people(const Options& options, const Json& found) {
  std::string text;
  for (const auto& member : found.at("members")) {
    if (!text.empty()) text += '\n';
    text += said(member, "login") + (member.at("owner").get<bool>() ? "  (owner)" : "");
  }
  for (const auto& invitation : found.at("invitations"))
    text += "\n" + said(invitation, "login") +
            (invitation.at("expired").get<bool>() ? "  (invitation expired)" : "  (invited)");
  const auto& devices = found.at("devices_still_syncing");
  if (!devices.empty()) text += "\n\nCan still sync, though their person can't push any more:";
  for (const auto& device : devices)
    text += "\n  " + std::to_string(device.at("deploy_key_id").get<long long>()) + "  " +
            said(device, "device_name", "unnamed device") + " (" + said(device, "login") + ")";
  if (!devices.empty()) text += "\nUse 'holderctl github remove-device <key-id>' to stop one.";
  return finish(options, found, text);
}

int invite(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  const auto result =
      request(paths, http::verb::post, project + "/invitations", {{"login", options.values[0]}});
  const auto outcome = json_string(result, "outcome");
  const auto who = printable(options.values[0]);
  return finish(
      options,
      result,
      meaning(
          {{"invited", "Invited " + who + ". They accept it on GitHub."},
           {"already_invited", who + " is invited already."},
           {"already_contributor", who + " can work on this project already."},
           {"granted_push", who + " can now work on this project."},
           {"no_such_account", "GitHub has no account called " + who + "."}},
          outcome
      ),
      outcome != "no_such_account"
  );
}

int uninvite(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  const auto wanted = lower_ascii(options.values[0]);
  const auto who = printable(options.values[0]);
  const auto found = request(paths, http::verb::get, project + "/contributors");
  for (const auto& invitation : found.at("invitations")) {
    if (lower_ascii(json_string(invitation, "login")) != wanted) continue;
    const auto result = request(
        paths,
        http::verb::delete_,
        project + "/invitations/" +
            std::to_string(invitation.at("invitation_id").get<long long>()) +
            "?login=" + url_encode_component(json_string(invitation, "login"))
    );
    const auto outcome = json_string(result, "outcome");
    return finish(
        options,
        result,
        meaning(
            {{"cancelled", "Cancelled the invitation to " + who + "."},
             {"accepted_first",
              who + " accepted first. Use 'holderctl github remove' to remove them."},
             {"still_there", "GitHub still lists the invitation. Try again."},
             {"unconfirmed", "Couldn't check whether the invitation is gone. Try again."}},
            outcome
        ),
        outcome == "cancelled"
    );
  }
  throw CliError("not_found", "There's no invitation for " + who + ".");
}

// The account's ID, from the people on the project or the devices they left behind.
long long account_id_of(const Json& found, const std::string& login) {
  const auto wanted = lower_ascii(login);
  for (const auto* list : {"members", "devices_still_syncing"})
    for (const auto& item : found.at(list))
      if (lower_ascii(json_string(item, "login")) == wanted && !item.at("account_id").is_null())
        return item.at("account_id").get<long long>();
  throw CliError("not_found", printable(login) + " isn't on this project.");
}

int remove(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  const auto who = printable(options.values[0]);
  const auto id =
      account_id_of(request(paths, http::verb::get, project + "/contributors"), options.values[0]);
  const auto result =
      request(paths, http::verb::delete_, project + "/contributors/" + std::to_string(id));
  const auto outcome = json_string(result, "outcome");
  auto text = meaning(
      {{"removed", "Removed " + who + "."},
       {"is_owner", who + " owns the repository, so can't be removed."},
       {"is_yourself", "That's you. You'd lose your own access."},
       {"still_there", "GitHub still lists " + who + ". Try again."},
       {"access_elsewhere",
        who + " can still push through an organization, so their devices were kept."},
       {"unconfirmed", "Couldn't check whether " + who + " is gone. Try again."}},
      outcome
  );
  bool done = outcome == "removed" && result.at("problem").is_null();
  for (const auto& device : result.at("devices")) {
    const auto became = json_string(device, "outcome");
    text += "\n  Device " + std::to_string(device.at("deploy_key_id").get<long long>()) + ": " +
            meaning(
                {{"removed", "removed"},
                 {"not_forgotten", "can't sync, but the project still lists it"},
                 {"still_there", "CAN STILL SYNC"},
                 {"unsure",
                  "CAN STILL SYNC. The project lists it as theirs, but its key on GitHub "
                  "doesn't say so"}},
                became
            );
    if (became != "removed") done = false;
  }
  if (result.at("records_unread").get<bool>()) {
    text += "\nThe project's list of devices couldn't be read, so one may have been missed.";
    done = false;
  }
  if (!done && outcome == "removed") text += "\nRun this again to finish.";
  return finish(options, result, text, done);
}

int requests(const holder::core::Paths& paths, const Options& options) {
  Json found;
  const auto project = project_id_of(paths, options.project);
  if (options.check) request(paths, http::verb::post, "/github/device-requests/check");
  found = request(
      paths,
      http::verb::get,
      "/github/device-requests?project_id=" + url_encode_component(project)
  );
  std::string text;
  for (const auto& pending : found.at("pending")) {
    const auto number = std::to_string(pending.at("issue_number").get<int>());
    text += number + "  ";
    if (pending.at("request").is_null()) {
      text += "unreadable, so it can only be declined";
    } else {
      text += said(pending.at("request"), "device_name", "unnamed device");
    }
    text += ", from " + said(pending.at("author"), "login");
    if (pending.at("has_access").get<bool>()) text += "  (can sync; approve to finish)";
    if (!pending.at("key_fingerprint").is_null())
      text += "\n    " + said(pending, "key_fingerprint");
    text += '\n';
  }
  if (found.at("pending").empty()) text = "No devices are waiting.\n";
  for (const auto& device : found.at("removed"))
    text += "Removed " + said(device, "device_name", "a device") + " (" +
            said(device, "login", "unknown") + "), as they can't push any more.\n";
  if (!found.at("hidden").empty())
    text += "GitHub doesn't show the repository to this account. If it's yours, install Holder's "
            "GitHub App on it.\n";
  if (!found.at("problem").is_null())
    text += "The last check didn't finish: " +
            meaning(
                {{"github_sign_in_required", "sign in with 'holderctl github login'"},
                 {"github_offline", "GitHub couldn't be reached"},
                 {"github_rate_limited", "GitHub is limiting requests"}},
                json_string(found, "problem")
            ) +
            ".\n";
  if (found.at("checked_at").is_null() && found.at("problem").is_null())
    text += "Not checked yet: use --check.\n";
  text.pop_back();
  return finish(options, found, text);
}

Json pending_request(
    const holder::core::Paths& paths,
    const std::string& project_id,
    const std::string& number
) {
  const auto found = request(
      paths,
      http::verb::get,
      "/github/device-requests?project_id=" + url_encode_component(project_id)
  );
  for (const auto& pending : found.at("pending"))
    if (std::to_string(pending.at("issue_number").get<int>()) == number) return pending;
  throw CliError(
      "not_found",
      "No request " + printable(number) +
          " is waiting. Use 'holderctl github requests --check' to look again."
  );
}

int approve(
    const holder::core::Paths& paths,
    const Options& options,
    const std::string& project_id
) {
  const auto pending = pending_request(paths, project_id, options.values[0]);
  if (pending.at("request").is_null())
    throw CliError("unreadable", "That request can't be read, so it can only be declined.");
  const auto what = said(pending.at("request"), "device_name", "the device");
  if (!options.json)
    std::cerr << "Adding " << what << ", from " << said(pending.at("author"), "login") << " ("
              << said(pending, "key_fingerprint") << ")\n";
  const auto result = request(
      paths,
      http::verb::post,
      "/projects/" + url_encode_component(project_id) + "/github/device-requests/" +
          options.values[0] + "/approve",
      {{"author_id", pending.at("author").at("account_id")}, {"request", pending.at("request")}}
  );
  const auto outcome = json_string(result, "outcome");
  auto text = meaning(
      {{"added", "Added " + what + ". It can sync now."},
       {"key_conflict",
        "Its key is already on the repository, but read-only or for someone else. Remove it on "
        "GitHub first."},
       {"added_not_recorded", "It can sync, but the project doesn't list it. Approve it again."},
       {"added_not_closed", "It can sync, but its request is still open. Approve it again."}},
      outcome
  );
  if (outcome == "not_added")
    text = "Not added: " +
           meaning(
               {{"unreadable", "it isn't a request for this repository"},
                {"changed",
                 "the request has changed or was dealt with. Look again with 'holderctl "
                 "github requests --check'"},
                {"not_allowed", "whoever asked can't push to the repository. Invite them first"},
                {"unconfirmed", "GitHub couldn't confirm what they can do"}},
               json_string(result, "decision")
           ) +
           ".";
  return finish(options, result, text, outcome == "added");
}

int decline(
    const holder::core::Paths& paths,
    const Options& options,
    const std::string& project_id
) {
  const auto pending = pending_request(paths, project_id, options.values[0]);
  const auto result = request(
      paths,
      http::verb::post,
      "/projects/" + url_encode_component(project_id) + "/github/device-requests/" +
          options.values[0] + "/decline",
      {{"request", pending.at("request")}}
  );
  const auto outcome = json_string(result, "outcome");
  return finish(
      options,
      result,
      meaning(
          {{"declined", "Declined."},
           {"not_open", "It was dealt with already."},
           {"has_access", "That device can sync already. Remove it first."}},
          outcome
      ),
      outcome != "has_access"
  );
}

int devices(const Options& options, const Json& found) {
  std::string text;
  for (const auto& device : found.at("devices")) {
    const bool can_sync = !device.at("title").is_null();
    // One whose key doesn't name it is called what GitHub calls it.
    const auto name = said(device, "device_name", said(device, "title", "unnamed device"));
    text += std::to_string(device.at("deploy_key_id").get<long long>()) + "  " + name;
    if (!device.at("login").is_null()) text += " (" + said(device, "login") + ")";
    if (!can_sync) text += "  (can't sync; only the project still lists it)";
    if (!device.at("key_fingerprint").is_null()) text += "\n    " + said(device, "key_fingerprint");
    text += '\n';
  }
  if (found.at("devices").empty()) text = "Holder hasn't added any devices.\n";
  if (found.at("records_unread").get<bool>())
    text += "The project's list of devices couldn't be read, so one may be missing.\n";
  text.pop_back();
  return finish(options, found, text);
}

int remove_device(
    const holder::core::Paths& paths,
    const Options& options,
    const std::string& project
) {
  const auto result = request(
      paths,
      http::verb::delete_,
      project + "/devices/" + url_encode_component(options.values[0])
  );
  const auto outcome = json_string(result, "outcome");
  return finish(
      options,
      result,
      meaning(
          {{"removed", "Removed. The device can't sync any more."},
           {"not_forgotten",
            "The device can't sync any more, but the project still lists it. Run this again."},
           {"still_there", "GitHub didn't delete its key, so it can still sync. Try again."}},
          outcome
      ),
      outcome == "removed"
  );
}

int add(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  std::string text;
  if (options.values[0] == "-") {
    text = read_stdin_all();
  } else {
    std::ifstream in(options.values[0], std::ios::binary);
    if (!in) throw CliError("not_found", "Couldn't open " + printable(options.values[0]) + ".");
    text.assign(std::istreambuf_iterator<char>(in), {});
  }
  const auto sent = request(paths, http::verb::post, project + "/devices/read", {{"text", text}});
  const auto what = said(sent.at("request"), "device_name", "the device");
  Json account;
  if (options.owner)
    account =
        account_id_of(request(paths, http::verb::get, project + "/contributors"), *options.owner);
  if (!options.json)
    std::cerr << "Adding " << what << " (" << said(sent, "key_fingerprint") << ")\n";
  const auto result = request(
      paths,
      http::verb::post,
      project + "/devices",
      {{"request", sent.at("request")}, {"account_id", account}}
  );
  const auto outcome = json_string(result, "outcome");
  return finish(
      options,
      result,
      meaning(
          {{"added", "Added " + what + ". It can sync now."},
           {"not_added",
            "Not added: " + printable(options.owner.value_or("they")) +
                " can't push to the repository."},
           {"key_conflict",
            "Its key is already on the repository, but read-only or for someone else."},
           {"added_not_recorded", "It can sync, but the project doesn't list it. Add it again."}},
          outcome
      ),
      outcome == "added"
  );
}

int join(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  Json file = nullptr;
  if (options.file) {
    std::ifstream in(*options.file, std::ios::binary);
    if (!in) throw CliError("file_unreadable", "Couldn't read " + *options.file + ".");
    file = std::string(std::istreambuf_iterator<char>(in), {});
  }
  const auto result = request(paths, http::verb::post, project + "/join", {{"file", file}});
  const auto outcome = json_string(result, "outcome");
  return finish(
      options,
      result,
      meaning(
          {{"joined", "You're in. Use 'holderctl sync now' to get the project's cards."},
           {"already_in", "You can already work on this project."},
           {"read_only", "You can only read this project. Ask its owner to invite you."},
           {"invitation_expired", "Your invitation has expired. Ask the owner to invite you again."
           },
           {"not_invited",
            "This account has no invitation to this project. Check that you're signed in as the "
            "person who was invited."}},
          outcome
      ),
      outcome == "joined" || outcome == "already_in"
  );
}

int setup(const holder::core::Paths& paths, const Options& options, const std::string& project) {
  const auto result = request(paths, http::verb::post, project + "/repository");
  const auto outcome = json_string(result, "outcome");
  return finish(
      options,
      result,
      outcome == "ready" ? "The project is set up in " + json_string(result, "repository") +
                               ". Use 'holderctl sync now' to fill it."
      : outcome == "app_needed"
          ? "Allow Holder on your GitHub account, then run this again: " +
                json_string(result, "url")
          : json_string(result, "repository") +
                " is public. Make it private, then run this again: " + json_string(result, "url"),
      outcome == "ready"
  );
}

} // namespace

int command_github(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc >= 3 && std::string_view(argv[argc - 1]) == "--help") {
    std::cout << kUsage << '\n';
    return 0;
  }
  const auto options = read_options(argc, argv);
  if (options.action == "login") return login(paths, options);
  if (options.action == "logout")
    return finish(options, request(paths, http::verb::delete_, "/github/account"), "Signed out.");
  if (options.action == "status") return status(paths, options);
  if (options.action == "requests") return requests(paths, options);

  const auto project_id = project_id_of(paths, options.project);
  const auto project = "/projects/" + url_encode_component(project_id) + "/github";
  if (options.action == "people")
    return people(options, request(paths, http::verb::get, project + "/contributors"));
  if (options.action == "devices")
    return devices(options, request(paths, http::verb::get, project + "/devices"));
  if (options.action == "add") return add(paths, options, project);
  if (options.action == "setup") return setup(paths, options, project);
  if (options.action == "join") return join(paths, options, project);
  if (options.action == "invite") return invite(paths, options, project);
  if (options.action == "uninvite") return uninvite(paths, options, project);
  if (options.action == "remove") return remove(paths, options, project);
  if (options.action == "approve") return approve(paths, options, project_id);
  if (options.action == "decline") return decline(paths, options, project_id);
  if (options.action == "remove-device") return remove_device(paths, options, project);

  const bool on = options.values[0] == "on";
  return finish(
      options,
      request(paths, http::verb::put, project + "/automatic-approval", {{"enabled", on}}),
      on ? "Devices of people who can push will be added without asking."
         : "You'll be asked about each device."
  );
}

} // namespace holder::cli
