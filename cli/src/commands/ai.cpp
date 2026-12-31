#include "commands/AiRun.h"
#include "commands/Commands.h"
#include "commands/Interrupt.h"
#include "commands/Support.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <thread>
#include <vector>

namespace holder::cli {
namespace {

namespace http = boost::beast::http;
using Json = nlohmann::json;
using namespace std::chrono_literals;

// The daemon answered, but with an error.
struct ProviderError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

Json provider_request(
    const DaemonConnection& connection,
    http::verb method,
    const std::string& path,
    const std::optional<Json>& body = std::nullopt
) {
  const auto response = http_json_request(connection, method, path, 40s, body);
  if (response.status != http::status::ok || !response.payload.value("ok", false)) {
    throw ProviderError(api_error_message(response, "Provider request failed."));
  }
  return response.payload.at("data");
}

void print_accounts(const Json& accounts, bool as_json) {
  if (as_json) {
    std::cout << accounts.dump() << '\n';
    return;
  }
  if (accounts.empty()) {
    std::cout << "No connected accounts.\n";
    return;
  }
  for (const auto& account : accounts) {
    const auto id = json_string(account, "id");
    const auto email = json_string(account, "email");
    std::cout << (account.value("active", false) ? "* " : "  ") << id;
    if (!email.empty()) std::cout << "  " << email;
    if (account.value("needs_sign_in", false))
      std::cout << " (sign-in required)";
    else if (!account.value("allows_plan_use", false))
      std::cout << " (plan permission missing)";
    std::cout << '\n';
  }
}

Json api_key_status(const DaemonConnection& connection, const std::string& name) {
  const auto catalog = provider_request(connection, http::verb::get, "/ai/providers/catalog");
  const auto& known = catalog.at("providers");
  const auto found = std::ranges::find_if(known, [&](const Json& item) {
    return json_string(item, "id") == name;
  });
  if (found == known.end()) throw std::runtime_error("Unknown provider: " + name);

  Json key = {{"configured", found->value("configured", false)}, {"enabled", false}};
  if (key["configured"]) {
    key["enabled"] = found->value("enabled", false);
    const auto saved_keys =
        provider_request(connection, http::verb::get, "/ai/providers/credentials");
    for (const auto& saved : saved_keys.at("providers"))
      if (json_string(saved, "provider") == name)
        key["preview"] = json_string(saved, "api_key_preview");
  }
  return key;
}

// What the provider's requests can use: a connected plan, an API key, both or neither. Each run
// says which it wants, so neither stands in for the other.
Json provider_status(const DaemonConnection& connection, const std::string& name) {
  auto key = api_key_status(connection, name);
  Json plan = nullptr;
  if (name == "chadjeopardy") {
    plan = {{"enabled", true}, {"accounts", Json::array()}};
    try {
      plan["accounts"] =
          provider_request(connection, http::verb::get, "/ai/providers/" + name + "/accounts");
    } catch (const ProviderError& error) {
      plan["error"] = error.what(); // The API key works without the plan's sign-in.
    }
    const auto settings = provider_request(connection, http::verb::get, "/ai/providers/settings");
    for (const auto& setting : settings.at("providers"))
      if (json_string(setting, "provider") == name + "-plan")
        plan["enabled"] = setting.value("enabled", true);
  }
  return {{"provider", name}, {"plan", std::move(plan)}, {"api_key", std::move(key)}};
}

void print_api_key(const Json& key) {
  if (!key.at("configured").get<bool>())
    std::cout << "API key: not set\n";
  else
    std::cout << "API key: " << (key.at("enabled").get<bool>() ? "ready" : "switched off") << " ("
              << json_string(key, "preview") << ")\n";
}

void print_status(const Json& status) {
  const auto& plan = status.at("plan");
  if (!plan.is_null()) {
    const auto& accounts = plan.at("accounts");
    const bool ready = std::ranges::any_of(accounts, [](const Json& account) {
      return account.value("active", false) && account.value("allows_plan_use", false) &&
             !account.value("needs_sign_in", false);
    });
    std::cout << "Plan: "
              << (plan.contains("error")            ? "can't be read"
                  : !plan.at("enabled").get<bool>() ? "switched off"
                  : ready                           ? "ready"
                  : accounts.empty()                ? "not connected"
                                                    : "not ready")
              << '\n';
    if (plan.contains("error")) std::cout << "  " << json_string(plan, "error") << '\n';
    if (!accounts.empty()) print_accounts(accounts, false);
  }
  print_api_key(status.at("api_key"));
}

// Leaves the plan alone, so a problem with its sign-in doesn't get in the way.
int change_api_key(
    const DaemonConnection& connection,
    const std::string& provider,
    bool remove,
    bool as_json
) {
  const auto name = lower_ascii(provider);
  // Checks the name before asking for a key.
  (void)api_key_status(connection, name);
  if (remove) {
    provider_request(
        connection,
        http::verb::delete_,
        "/ai/providers/credentials/" + url_encode_component(name)
    );
  } else {
    // Never an argument, which other programs and the shell's history would see.
    const auto key = read_secret("API key: ");
    if (key.empty()) throw std::runtime_error("No API key was given.");
    provider_request(
        connection,
        http::verb::put,
        "/ai/providers/credentials",
        std::make_optional<Json>({{"provider", name}, {"api_key", key}})
    );
  }
  auto key = api_key_status(connection, name);
  if (as_json)
    std::cout << Json{{"provider", name}, {"api_key", std::move(key)}}.dump() << '\n';
  else
    print_api_key(key);
  return 0;
}

std::string active_account(const Json& accounts) {
  for (const auto& account : accounts) {
    if (account.value("active", false)) return account.at("id").get<std::string>();
  }
  throw std::runtime_error("No active account. Specify an account ID from provider status.");
}

int sign_in(
    const DaemonConnection& connection,
    const std::string& path,
    const std::string& account,
    bool no_browser,
    bool as_json,
    bool consent,
    bool recover
) {
  const Interrupt interrupt;
  const auto target = path + "/sign-in";
  auto query = account.empty() ? "" : "?account=" + url_encode_component(account);
  if (consent) query += "&mode=consent";
  if (recover) query = "?mode=recover";
  auto progress = provider_request(connection, http::verb::post, target + query);
  const auto attempt = target + "/" + url_encode_component(progress.at("id").get<std::string>());
  std::string previous_url;
  while (json_string(progress, "status") == "pending") {
    if (Interrupt::requested()) {
      provider_request(connection, http::verb::delete_, attempt);
      return 130;
    }
    const auto url = json_string(progress, "authorization_url");
    if (url != previous_url) {
      if (!url.starts_with("https://")) throw std::runtime_error("Invalid provider sign-in URL.");
      if (no_browser) {
        std::cerr << "Open this URL in the browser on this device:\n" << url << '\n';
      } else {
        try {
          open_external_uri(url);
        } catch (const std::exception&) {
          std::cerr << "Open the address shown above in a browser on this device.\n";
        }
        std::cerr << "Complete sign-in in your browser. Press Ctrl+C to cancel.\n";
      }
      previous_url = url;
    }
    std::this_thread::sleep_for(500ms);
    progress = provider_request(connection, http::verb::get, attempt);
  }
  if (json_string(progress, "status") != "connected") {
    throw std::runtime_error(json_string(progress, "message", "Provider sign-in did not complete.")
    );
  }
  const auto message = json_string(progress, "message");
  if (!message.empty()) std::cerr << message << '\n';
  print_accounts(provider_request(connection, http::verb::get, path + "/accounts"), as_json);
  return 0;
}

} // namespace

int command_ai(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc >= 3 && std::string_view(argv[2]) == "run") return command_ai_run(paths, argc, argv);
  constexpr auto usage =
      "Usage: holderctl ai run --help\n"
      "Usage: holderctl ai provider login|cancel|status|models|use|logout <provider> "
      "[account-id or attempt-id] [--no-browser] [--consent] [--recover] [--json]\n"
      "Usage: holderctl ai provider set-key|remove-key <provider> [--json]\n"
      "set-key asks for the API key, or reads it from standard input.";
  if ((argc == 3 || argc == 4) && std::string_view(argv[argc - 1]) == "--help") {
    std::cout << usage << '\n';
    return 0;
  }
  if (argc < 5 || std::string_view(argv[2]) != "provider") {
    throw CliError("invalid_usage", usage, {}, "", 2);
  }
  const std::string action = argv[3];
  const auto path = "/ai/providers/" + url_encode_component(argv[4]);
  const bool as_json = json_output_requested(argc, argv);
  std::string account;
  bool no_browser = false;
  bool consent = false;
  bool recover = false;
  for (int index = 5; index < argc; ++index) {
    const std::string argument = argv[index];
    if (argument == "--json") continue;
    if (argument == "--no-browser" && action == "login") {
      no_browser = true;
    } else if (argument == "--consent" && action == "login") {
      consent = true;
    } else if (argument == "--recover" && action == "login") {
      recover = true;
    } else if (account.empty() && !argument.starts_with("-")) {
      account = argument;
    } else {
      throw CliError("invalid_usage", usage, {}, "", 2);
    }
  }
  if ((action != "login" && action != "status" && action != "models" && action != "use" &&
       action != "logout" && action != "cancel" && action != "set-key" && action != "remove-key") ||
      ((action == "status" || action == "models" || action == "set-key" || action == "remove-key"
       ) &&
       !account.empty()) ||
      ((action == "use" || action == "cancel" || consent) && account.empty()) ||
      (recover && !account.empty())) {
    throw CliError("invalid_usage", usage, {}, "", 2);
  }
  const auto connection = read_secure_daemon_connection(paths);
  if (action == "login")
    return sign_in(connection, path, account, no_browser, as_json, consent, recover);
  if (action == "set-key" || action == "remove-key")
    return change_api_key(connection, argv[4], action == "remove-key", as_json);
  if (action == "status") {
    const auto status = provider_status(connection, lower_ascii(argv[4]));
    if (as_json)
      std::cout << status.dump() << '\n';
    else
      print_status(status);
    return 0;
  }
  if (action == "cancel") {
    const auto progress = provider_request(
        connection,
        http::verb::delete_,
        path + "/sign-in/" + url_encode_component(account)
    );
    std::cout << (as_json ? progress.dump() : json_string(progress, "status")) << '\n';
    return 0;
  }
  if (action == "models") {
    const auto models = provider_request(connection, http::verb::get, path + "/plan/models");
    if (as_json) {
      std::cout << models.dump() << '\n';
    } else {
      for (const auto& model : models)
        std::cout << json_string(model, "id") << "  " << json_string(model, "display_name") << '\n';
    }
    return 0;
  }
  const auto accounts = path + "/accounts";
  if (account.empty())
    account = active_account(provider_request(connection, http::verb::get, accounts));
  const auto target = accounts + "/" + url_encode_component(account);
  if (action == "use") {
    print_accounts(provider_request(connection, http::verb::put, target + "/active"), as_json);
  } else {
    const auto result = provider_request(connection, http::verb::delete_, target);
    if (as_json)
      std::cout << result.dump() << '\n';
    else {
      if (!result.value("revocation_confirmed", false)) {
        std::cerr << "Signed out locally. Remote revocation was not confirmed. "
                     "Manage access in the provider’s settings.\n";
      }
      print_accounts(result.at("accounts"), false);
    }
  }
  return 0;
}

} // namespace holder::cli
