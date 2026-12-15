#include "commands/Commands.h"

#include "commands/Common.h"
#include "commands/Support.h"

#include <boost/asio.hpp>
#include <boost/process/v2/environment.hpp>
#include <boost/process/v2/process.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace holder::cli {

namespace {

namespace http = boost::beast::http;

std::vector<std::string> pack_command_arguments(int argc, char* argv[]) {
  std::vector<std::string> args;
  for (int index = 2; index < argc; ++index)
    if (std::string_view(argv[index]) != "--json") args.emplace_back(argv[index]);
  return args;
}

int command_packs(
    const holder::core::Paths& paths,
    const std::vector<std::string>& args,
    bool json,
    const std::string& kind,
    http::status install_status
) {
  const std::string endpoint = "/" + kind + "-packs";
  const auto catalog = [&] {
    return card_api_request(paths, http::verb::get, endpoint).at("data").at("packs");
  };
  if (args == std::vector<std::string>{"packs", "list"}) {
    const auto packs = catalog();
    if (json) {
      std::cout << packs.dump(2) << '\n';
    } else {
      for (const auto& pack : packs) {
        std::cout << json_string(pack, "pack_id") << "  " << json_string(pack, "status") << "  "
                  << pack.at("download_bytes").get<long long>() << " bytes";
        if (kind == "translation") {
          const auto target = json_string(pack, "target_language");
          const auto target_name = target == "en" ? "English" : target == "fr" ? "French" : target;
          std::cout << "  " << json_string(pack, "source_name") << " to " << target_name;
        }
        if (json_string(pack, "status") == "installing")
          std::cout << " (" << pack.at("received_bytes").get<long long>() << " downloaded)";
        std::cout << '\n';
      }
      if (packs.empty()) std::cout << "No " << kind << " packs are available for this daemon.\n";
    }
    return 0;
  }
  if (args.size() != 3 || args[0] != "packs" || args[1] != "install")
    throw std::invalid_argument("Use holderctl " + kind + " packs list or packs install <pack-id>");
  const auto& id = args[2];
  auto pack = card_api_request(
                  paths,
                  http::verb::post,
                  endpoint + "/" + url_encode_component(id) + "/install",
                  nlohmann::json::object(),
                  install_status
  )
                  .at("data");
  if (!json && json_string(pack, "status") == "installing")
    std::cerr << "Installing " << id << " (" << pack.at("download_bytes").get<long long>()
              << " bytes).\n";
  while (json_string(pack, "status") == "installing") {
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const auto packs = catalog();
    const auto found = std::ranges::find_if(packs, [&](const auto& candidate) {
      return json_string(candidate, "pack_id") == id;
    });
    if (found == packs.end()) throw std::runtime_error("The pack is no longer available");
    pack = *found;
  }
  if (json_string(pack, "status") != "installed")
    throw CliError(
        kind + "_pack_install_failed",
        json_string(pack, "error", "Could not install the " + kind + " pack"),
        pack
    );
  if (json)
    std::cout << pack.dump(2) << '\n';
  else
    std::cout << "Installed " << id << ".\n";
  return 0;
}

} // namespace

int command_translation(const holder::core::Paths& paths, int argc, char* argv[]) {
  const auto args = pack_command_arguments(argc, argv);
  const bool json = json_output_requested(argc, argv);
  if (args.empty() || args.front() != "primary-language")
    return command_packs(paths, args, json, "translation", http::status::accepted);

  const bool set_language = args.size() >= 2;
  const bool seed_if_unset = args.size() == 3 && args[2] == "--if-unset";
  if ((args.size() > 2 && !seed_if_unset) || (set_language && args[1].starts_with("-")))
    throw std::invalid_argument(
        "Usage: holderctl translation primary-language [language [--if-unset]] [--json]"
    );
  auto body = nlohmann::json::object();
  if (set_language) body["language"] = args[1];
  if (seed_if_unset) body["seed_if_unset"] = true;
  const auto settings = card_api_request(
      paths,
      set_language ? http::verb::put : http::verb::get,
      "/translation/primary-language",
      body,
      http::status::ok,
      /* require_envelope = */ false
  );
  if (json) {
    std::cout << settings.dump(2) << '\n';
  } else {
    std::cout << "Primary language: " << settings.at("language").get<std::string>() << '\n'
              << "Supported languages:";
    for (const auto& language : settings.at("supported_languages"))
      std::cout << ' ' << language.get<std::string>();
    std::cout << '\n';
  }
  return 0;
}

int command_ocr(const holder::core::Paths& paths, int argc, char* argv[]) {
  return command_packs(
      paths,
      pack_command_arguments(argc, argv),
      json_output_requested(argc, argv),
      "ocr",
      http::status::ok
  );
}

std::string openapi_url(const holder::core::Paths& paths) {
  try {
    const auto info = read_server_info(paths);
    const auto bind = json_string(info.json, "bind", "127.0.0.1");
    const int port = json_int(info.json, "port", 11499);
    return "http://" + bind + ":" + std::to_string(port) + "/docs";
  } catch (const std::exception&) {
    return "http://127.0.0.1:11499/docs";
  }
}

int command_openapi(const holder::core::Paths& paths, int argc, char* argv[]) {
  bool url_only = false;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--url") {
      url_only = true;
    } else {
      throw std::runtime_error("Unknown openapi option: " + arg);
    }
  }

  const auto url = openapi_url(paths);
  if (url_only) {
    std::cout << url << "\n";
    return 0;
  }

  open_external_uri(url);
  return 0;
}

int command_restart() {
#if defined(__linux__)
  const auto systemctl = boost::process::v2::environment::find_executable("systemctl");
  if (systemctl.empty()) {
    throw std::runtime_error("systemctl not found; restart holder-daemon.service manually"
    ); // LCOV_EXCL_LINE: depends on host PATH contents.
  }

  boost::asio::io_context ioc;
  boost::process::v2::process proc(
      ioc.get_executor(),
      systemctl,
      {"--user", "restart", "holder-daemon.service"}
  );

  boost::system::error_code ec;
  const int exit_code = proc.wait(ec);
  if (ec) {
    // LCOV_EXCL_START
    throw std::runtime_error("Failed to run systemctl: " + ec.message());
    // LCOV_EXCL_STOP
  }
  if (exit_code != 0) {
    throw std::runtime_error(
        "systemctl --user restart holder-daemon.service failed with exit code " +
        std::to_string(exit_code)
    );
  }

  std::cout << "Holder daemon restarted. A new local API token was generated.\n";
  return 0;
#else
  throw std::runtime_error("restart is not supported on this platform yet"); // LCOV_EXCL_LINE
#endif
}

int command_database(int argc, char* argv[], const char* holderctl_path) {
  if (argc < 3 || std::string(argv[2]) != "rebuild") {
    throw std::runtime_error("Usage: holderctl database rebuild [--dry-run]");
  }
  bool dry_run = false;
  for (int i = 3; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--dry-run")
      dry_run = true;
    else
      throw std::runtime_error("Unknown database rebuild option: " + arg);
  }

  boost::filesystem::path daemon;
  if (holderctl_path && *holderctl_path) {
    std::error_code ec;
    const auto ctl = std::filesystem::absolute(holderctl_path, ec);
    if (!ec) {
#ifdef _WIN32
      const auto sibling = ctl.parent_path() / "holderd.exe";
#else
      const auto sibling = ctl.parent_path() / "holderd";
#endif
      if (std::filesystem::is_regular_file(sibling))
        daemon = boost::filesystem::path(sibling.string());
    }
  }
  if (daemon.empty()) daemon = boost::process::v2::environment::find_executable("holderd");
  if (daemon.empty()) {
    throw std::runtime_error("holderd was not found next to holderctl or on PATH");
  }

  std::vector<std::string> args = {"--rebuild-database"};
  if (dry_run) args.push_back("--dry-run");
  boost::asio::io_context ioc;
  boost::process::v2::process proc(ioc.get_executor(), daemon, args);
  boost::system::error_code ec;
  const int exit_code = proc.wait(ec);
  if (ec) throw std::runtime_error("Failed to run holderd rebuild: " + ec.message());
  return exit_code;
}

int command_logs(const holder::core::Paths& paths, int argc, char* argv[]) {
  const auto log_path = paths.log_dir() / "server.log";
  bool follow = false;
  bool path_only = false;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--follow" || arg == "-f") {
      follow = true;
    } else if (arg == "--path") {
      path_only = true;
    } else {
      throw std::runtime_error("Unknown logs option: " + arg);
    }
  }

  if (path_only) {
    std::cout << log_path.string() << "\n";
    return 0;
  }

  if (follow) {
#if !defined(_WIN32)
    const auto tail = boost::process::v2::environment::find_executable("tail");
    if (tail.empty()) {
      // LCOV_EXCL_START
      throw std::runtime_error("tail not found; log file is: " + log_path.string());
      // LCOV_EXCL_STOP
    }

    boost::asio::io_context ioc;
    boost::process::v2::process proc(ioc.get_executor(), tail, {"-f", log_path.string()});

    boost::system::error_code ec;
    const int exit_code = proc.wait(ec);
    if (ec) {
      // LCOV_EXCL_START
      throw std::runtime_error("Failed to run tail: " + ec.message());
      // LCOV_EXCL_STOP
    }
    return exit_code;
#else
    throw std::runtime_error("logs --follow is not supported on this platform yet"
    ); // LCOV_EXCL_LINE
#endif
  }

  std::ifstream in(log_path);
  if (!in.is_open()) {
    throw std::runtime_error("Holder daemon log file not found: " + log_path.string());
  }
  std::cout << in.rdbuf();
  return 0;
}

} // namespace holder::cli
