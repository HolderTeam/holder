#include "commands/Commands.h"
#include "commands/Support.h"

#include <boost/system/system_error.hpp>

#include <iostream>
#include <optional>
#include <sstream>
#include <string>

namespace holder::cli {
namespace {

const char* sync_usage() {
  return "Usage:\n"
         "  holderctl sync status [--project <id-or-name>] [--json]\n"
         "  holderctl sync remote [URL] [--project <id-or-name>] [--json]\n"
         "  holderctl sync disconnect [--project <id-or-name>] [--json]\n"
         "  holderctl sync test [URL] [--project <id-or-name>] [--json]\n"
         "  holderctl sync pull [--project <id-or-name>] [--json]\n"
         "  holderctl sync now [--project <id-or-name>] [--json]\n"
         "  holderctl sync push [--project <id-or-name>] [--json]\n"
         "\nInspect Git sync state, configure or test the remote, and force synchronization.\n"
         "Remote without a URL shows the configured remote; disconnect removes it.\n"
         "Test checks reachability without changing configuration or fetching.\n"
         "Pull fetches and reconciles remote changes immediately.\n"
         "Now pulls first and pushes only after a successful pull.\n"
         "Push sends commits on the default branch; it does not commit local edits.\n"
         "Test, pull, now, and push failures exit nonzero. Git result failures retain the daemon\n"
         "envelope under error.details.result with --json, on stderr. Successful JSON\n"
         "goes to stdout.\n"
         "Use --project to choose an exact project ID or name without changing the selection.\n"
         "Omit --project to use the selected project (or Home by default).\n"
         "Status counts describe the daemon's last observation, not a fresh Git check.\n"
         "Live activity and remote-behind counts are unavailable.\n"
         "Error text containing URLs or credential markers is redacted in all output.\n"
         "Remote URLs containing credentials, query strings, or fragments are redacted.\n"
         "\nExamples:\n"
         "  holderctl sync status\n"
         "  holderctl sync status --json\n"
         "  holderctl sync status --project \"Work\"\n"
         "  holderctl sync status --project \"Work\" --json\n"
         "  holderctl sync remote --project \"Work\"\n"
         "  holderctl sync remote git@example.com:team/work.git --project \"Work\"\n"
         "  holderctl sync disconnect --project \"Work\" --json\n"
         "  holderctl sync test --project \"Work\"\n"
         "  holderctl sync test https://example.com/team/work.git --json\n"
         "  holderctl sync pull --project \"Work\"\n"
         "  holderctl sync now --project \"Work\" --json\n"
         "  holderctl sync push --project \"Work\" --json";
}

// Git diagnostics may embed arbitrary credentials. Withhold the entire diagnostic
// when it contains a URL or credential marker rather than guessing secret boundaries.
std::string safe_diagnostic(const std::string& text) {
  const auto lower = lower_ascii(text);
  for (const auto* marker :
       {"://", "@", "token", "password", "credential", "bearer", "authorization"}) {
    if (lower.find(marker) != std::string::npos) return "[redacted]";
  }
  return text;
}

std::string safe_remote_url(const std::string& url) {
  if (url.find_first_of("?#") != std::string::npos) return "[redacted]";
  for (const char value : url) {
    const auto ch = static_cast<unsigned char>(value);
    if (ch < 32 || ch == 127) return "[redacted]";
  }
  const auto scheme = url.find("://");
  if (scheme != std::string::npos) {
    const auto end = url.find('/', scheme + 3);
    const auto authority =
        url.substr(scheme + 3, end == std::string::npos ? end : end - (scheme + 3));
    if (authority.find('@') != std::string::npos) return "[redacted]";
  } else if (url.find('@') != std::string::npos &&
             (url.rfind("git@", 0) != 0 || url.rfind('@') != 3)) {
    return "[redacted]";
  }
  return url;
}

void redact_diagnostics(nlohmann::json& value) {
  if (value.is_string()) {
    value = safe_diagnostic(value.get<std::string>());
  } else if (value.is_object()) {
    for (auto it = value.begin(); it != value.end(); ++it) {
      if ((it.key() == "remote_url" || it.key() == "git_remote_url") && it->is_string())
        *it = safe_remote_url(it->get<std::string>());
      else
        redact_diagnostics(*it);
    }
  } else if (value.is_array()) {
    // LCOV_EXCL_START: current sync responses do not emit diagnostic arrays; recurse defensively.
    for (auto& child : value)
      redact_diagnostics(child);
    // LCOV_EXCL_STOP
  }
}

std::string sync_project_id(
    const holder::core::Paths& paths,
    const std::optional<std::string>& reference
) {
  if (reference) {
    const auto projects = card_api_request(paths, boost::beast::http::verb::get, "/projects");
    return json_string(resolve_project(projects.at("data"), *reference), "project_id");
  }
  if (const auto id = read_configured_project_id(paths)) return *id;
  const auto projects = card_api_request(paths, boost::beast::http::verb::get, "/projects");
  for (const auto& project : projects.at("data")) {
    if (is_home_project(project, projects.at("data"))) return json_string(project, "project_id");
  }
  throw CliError("not_found", "Default Home project not found.");
}

// What to do after a push that did not succeed, as the daemon used to say.
const char* next_action(const std::string& status) {
  if (status == "non_fast_forward") return "pull_then_retry";
  if (status == "auth_failed") return "fix_auth_then_retry";
  if (status == "not_found") return "fix_remote_url_then_retry";
  if (status == "network_error" || status == "unknown_error") return "retry";
  return nullptr;
}

void print_sync_status(const nlohmann::json& data, bool has_remote) {
  const auto& sync = data;
  std::cout << "Project: " << json_string(data, "project_id") << "\n";
  std::cout << "Remote: " << (has_remote ? "configured" : "none") << "\n";
  const auto changes = sync.at("uncommitted_changes_count").get<int>();
  const auto commits = sync.at("unpushed_commits_count").get<int>();
  std::cout << "Recorded state: ";
  if (sync.at("updated_at").is_null()) {
    std::cout << "no sync state recorded";
  } else if (changes == 0 && commits == 0) {
    std::cout << "clean";
  } else {
    if (changes != 0) std::cout << changes << " local changes";
    if (changes != 0 && commits != 0) std::cout << ", ";
    if (commits != 0) std::cout << commits << " unpushed commits";
  }
  std::cout << "\nLast pull: " << json_string(sync, "last_pull_status", "not recorded")
            << "\nLast push: " << json_string(sync, "last_push_status", "not recorded") << "\n";
  if (!sync.at("last_sync_error").is_null()) {
    std::cout << "Last failure: " << json_string(sync, "last_sync_error") << "\n";
  }
  if (sync.contains("conflict_copies")) {
    for (const auto& pair : sync.at("conflict_copies")) {
      std::cout << "Conflict copy: " << json_string(pair.at("copy_card"), "card_id")
                << " (original: " << json_string(pair, "original_card_id") << ")\n";
    }
  }
  for (const auto* key :
       {"updated_at", "last_sync_error_at", "next_retry_at", "next_pull_retry_at"}) {
    if (!sync.at(key).is_null()) std::cout << key << ": " << sync.at(key) << "\n";
  }
}

} // namespace

int command_sync(const holder::core::Paths& paths, int argc, char* argv[]) {
  bool json_output = false;
  bool help = false;
  std::string action;
  std::optional<std::string> project_reference;
  std::optional<std::string> remote_url;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--json")
      json_output = true;
    else if (arg == "--help" || arg == "-h")
      help = true;
    else if (arg == "--project") {
      if (project_reference || i + 1 >= argc) {
        throw CliError("bad_request", sync_usage(), nlohmann::json::object(), "", 2);
      }
      const std::string value = argv[++i];
      if (trim_ascii_whitespace(value).empty() || value.front() == '-') {
        throw CliError("bad_request", sync_usage(), nlohmann::json::object(), "", 2);
      }
      project_reference = value;
    } else if (action.empty() &&
               (arg == "status" || arg == "remote" || arg == "disconnect" || arg == "test" ||
                arg == "pull" || arg == "now" || arg == "push")) {
      action = arg;
    } else if ((action == "remote" || action == "test") && !remote_url &&
               !trim_ascii_whitespace(arg).empty() && arg.front() != '-') {
      remote_url = arg;
    } else {
      throw CliError("bad_request", sync_usage(), nlohmann::json::object(), "", 2);
    }
  }
  if (help) {
    std::cout << sync_usage() << "\n";
    return 0;
  }
  if (action.empty()) throw CliError("bad_request", sync_usage(), nlohmann::json::object(), "", 2);

  try {
    const auto project_id = sync_project_id(paths, project_reference);
    const auto target = "/projects/" + url_encode_component(project_id);
    if (action == "pull" || action == "now") {
      auto payload = card_api_request(
          paths,
          boost::beast::http::verb::post,
          target + (action == "pull" ? "/git/pull" : "/git/sync"),
          nlohmann::json::object()
      );
      auto& data = payload.at("data");
      redact_diagnostics(data);
      if (!data.at("remote_url").is_null())
        data["remote_url"] = safe_remote_url(json_string(data, "remote_url"));

      const auto& pull = data.at("pull");
      const auto& push = data.at("push");
      std::ostringstream human;
      human << "Project: " << json_string(data, "project_id") << "\n";
      human << "Pull: " << json_string(pull, "status") << "\n";
      if (pull.at("conflicts_resolved").get<int>() != 0) {
        // LCOV_EXCL_START: presentation-only branch; conflict resolution is tested at the API
        // owner.
        human << "Conflict copies preserved: " << pull.at("conflicts_resolved")
              << "\nUse sync status to see the card IDs.\n";
        // LCOV_EXCL_STOP
      }
      if (pull.contains("changes") && pull.at("changes").is_object()) {
        // LCOV_EXCL_START: presentation-only lines; what a pull changes is tested at the API
        // owner.
        const auto& changes = pull.at("changes");
        const auto count = [&](const char* key) {
          return changes.contains(key) && changes.at(key).is_array() ? changes.at(key).size()
                                                                     : std::size_t{0};
        };
        if (const auto n = count("merged_card_ids"); n != 0)
          human << "Cards merged from both devices: " << n << "\n";
        if (const auto n = count("kept_out_of_trash_card_ids"); n != 0)
          human << "Cards kept out of Trash (edited on another device): " << n << "\n";
        if (const auto n = count("restored_from_trash_card_ids"); n != 0)
          human << "Cards restored from Trash (edited here): " << n << "\n";
        // LCOV_EXCL_STOP
      }
      if (action == "now") {
        human << "Push: "
              << (push.at("attempted").get<bool>() ? json_string(push, "status") : "not_attempted")
              << "\n";
      }
      if (json_string(data, "status") == "failed") {
        // The phase that failed names the failure: a pull before any push.
        const bool pull_failed = pull.at("attempted").get<bool>() && json_string(pull, "status") != "succeeded";
        const auto code = pull_failed ? (json_string(pull, "status") == "remote_unset" ? "remote_unset" : "pull_failed")
                                      : json_string(push, "status");
        const auto message = json_string(pull_failed ? pull : push, "error_message", "Git operation failed.");
        human << "Failure: " << message;
        throw CliError(
            code,
            message,
            {{"result", payload}},
            human.str() // LCOV_EXCL_LINE: exception-constructor cleanup duplicate.
        );
      }
      if (json_output)
        std::cout << payload.dump(2) << "\n";
      else
        std::cout << human.str();
      return 0;
    }
    if (action == "test" || action == "push") {
      auto body = nlohmann::json::object();
      if (remote_url) body["remote_url"] = *remote_url;
      auto payload = card_api_request(
          paths,
          boost::beast::http::verb::post,
          target + (action == "test" ? "/git/test-remote" : "/git/push"),
          body
      );
      auto& data = payload.at("data");
      if (!data.at("remote_url").is_null())
        data["remote_url"] = safe_remote_url(json_string(data, "remote_url"));
      redact_diagnostics(data);
      // A push's outcome is its push phase; a test's is the result itself.
      const auto& outcome = action == "push" ? data.at("push") : data;
      const auto status = json_string(outcome, "status");
      const bool ok = action == "test" ? status == "reachable" : json_string(data, "status") == "succeeded";
      std::ostringstream human;
      human << "Project: " << json_string(data, "project_id") << "\n";
      if (action == "test") {
        if (ok) human << "Remote: " << json_string(data, "remote_url", "none") << "\n";
        human << "Test: " << status << "\n";
        if (ok)
          human << "Remote refs: " << (data.at("remote_has_head").get<bool>() ? "present" : "none")
                << "\n";
      } else {
        human << "Push: " << status << "\nAhead: " << outcome.at("ahead_count")
              << "\nBehind: " << outcome.at("behind_count") << "\n";
        if (const auto next = next_action(status)) human << "Next action: " << next << "\n";
      }
      if (!ok) {
        const auto message = json_string(outcome, "error_message", "Git operation failed.");
        human << "Failure: " << message;
        throw CliError(
            status,
            message,
            {{"result", payload}},
            human.str() // LCOV_EXCL_LINE: exception-constructor cleanup duplicate.
        );
      }
      if (json_output)
        std::cout << payload.dump(2) << "\n";
      else
        std::cout << human.str();
      return 0;
    }
    if (action == "remote" || action == "disconnect") {
      const bool mutation = action == "disconnect" || remote_url.has_value();
      auto payload = card_api_request(paths, boost::beast::http::verb::get, target);
      // Whether the remote changes is whether the one stored differs.
      const auto& before = payload.at("data").at("git_remote_url");
      const bool changed = mutation && (remote_url ? before != nlohmann::json(*remote_url) : !before.is_null());
      if (mutation) {
        const auto body = nlohmann::json{
            {"git_remote_url", remote_url ? nlohmann::json(*remote_url) : nlohmann::json(nullptr)}};
        payload = card_api_request(paths, boost::beast::http::verb::patch, target, body);
      }
      auto& data = payload.at("data");
      if (!data.at("git_remote_url").is_null()) {
        data["git_remote_url"] = safe_remote_url(json_string(data, "git_remote_url"));
      }
      if (json_output) {
        std::cout << payload.dump(2) << "\n";
      } else if (mutation) {
        std::cout << "Project: " << json_string(payload.at("data"), "project_id") << "\n";
        if (action == "disconnect") {
          std::cout << (changed ? "Disconnected.\n" : "Already disconnected.\n");
        } else {
          std::cout << (changed ? "Remote set: " : "Remote unchanged: ")
                    << safe_remote_url(*remote_url) << "\n";
        }
      } else {
        const auto remote = json_string(payload.at("data"), "git_remote_url");
        std::cout << "Remote: " << (remote.empty() ? "none" : remote) << "\n";
      }
      return 0;
    }
    auto payload =
        card_api_request(paths, boost::beast::http::verb::get, target + "/git/sync-status");
    redact_diagnostics(payload.at("data").at("last_sync_error"));
    if (json_output) {
      std::cout << payload.dump(2) << "\n";
    } else {
      const auto project = card_api_request(paths, boost::beast::http::verb::get, target);
      const auto remote = json_string(project.at("data"), "git_remote_url");
      print_sync_status(payload.at("data"), !remote.empty());
    }
    return 0;
  } catch (const CliError& ex) {
    auto details = ex.details();
    redact_diagnostics(details);
    throw CliError(
        ex.code(),
        safe_diagnostic(ex.message()),
        details,
        safe_diagnostic(ex.what()),
        ex.exit_code()
    );
  } catch (const boost::system::system_error& ex) {
    throw CliError("network_error", safe_diagnostic(ex.what()));
  } catch (const std::exception& ex) {
    // LCOV_EXCL_START: final guard for malformed success payloads after typed/network errors.
    throw CliError(
        action == "status" ? "sync_status_failed" : "sync_request_failed",
        safe_diagnostic(ex.what())
    );
    // LCOV_EXCL_STOP
  } // LCOV_EXCL_LINE: catch cleanup after the typed/network guards.
}

} // namespace holder::cli
