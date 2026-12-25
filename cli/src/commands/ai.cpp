#include "commands/AiRun.h"
#include "commands/Commands.h"
#include "commands/Support.h"

#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>
#include <vector>

namespace holder::cli {
namespace {

namespace http = boost::beast::http;
using Json = nlohmann::json;
using namespace std::chrono_literals;

volatile std::sig_atomic_t login_interrupted = 0;

void interrupt_login(int) { login_interrupted = 1; }

class LoginSignal {
 public:
  LoginSignal() {
    login_interrupted = 0;
    previous_ = std::signal(SIGINT, interrupt_login);
  }
  ~LoginSignal() {
    if (previous_ != SIG_ERR) std::signal(SIGINT, previous_);
  }
  LoginSignal(const LoginSignal&) = delete;
  LoginSignal& operator=(const LoginSignal&) = delete;

 private:
  using Handler = void (*)(int);
  Handler previous_;
};

Json provider_request(
    const DaemonConnection& connection,
    http::verb method,
    const std::string& path
) {
  const auto response = http_json_request(connection, method, path, 40s);
  if (response.status != http::status::ok || !response.payload.value("ok", false)) {
    throw std::runtime_error(api_error_message(response, "Provider request failed."));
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
  const LoginSignal signals;
  const auto target = path + "/sign-in";
  auto query = account.empty() ? "" : "?account=" + url_encode_component(account);
  if (consent) query += "&mode=consent";
  if (recover) query = "?mode=recover";
  auto progress = provider_request(connection, http::verb::post, target + query);
  const auto attempt = target + "/" + url_encode_component(progress.at("id").get<std::string>());
  std::string previous_url;
  while (json_string(progress, "status") == "pending") {
    if (login_interrupted) {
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
      "[account-id or attempt-id] [--no-browser] [--consent] [--recover] [--json]";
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
       action != "logout" && action != "cancel") ||
      ((action == "status" || action == "models") && !account.empty()) ||
      ((action == "use" || action == "cancel" || consent) && account.empty()) ||
      (recover && !account.empty())) {
    throw CliError("invalid_usage", usage, {}, "", 2);
  }
  const auto connection = read_secure_daemon_connection(paths);
  if (action == "login")
    return sign_in(connection, path, account, no_browser, as_json, consent, recover);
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
  if (action == "status") {
    print_accounts(provider_request(connection, http::verb::get, accounts), as_json);
  } else {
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
  }
  return 0;
}

} // namespace holder::cli
