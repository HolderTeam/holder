#include "commands/Common.h"

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include <cerrno>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#ifndef _WIN32
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace holder::cli {
namespace {

template <typename T> void ignore_result(T&&) noexcept {}

} // namespace

CliError::CliError(
    std::string code,
    std::string message,
    nlohmann::json details,
    std::string human_message,
    int exit_code
)
    : std::runtime_error(human_message.empty() ? message : human_message),
      code_(std::move(code)),
      message_(std::move(message)),
      details_(std::move(details)),
      exit_code_(exit_code) {}

const std::string& CliError::code() const noexcept { return code_; }

const std::string& CliError::message() const noexcept { return message_; }

const nlohmann::json& CliError::details() const noexcept { return details_; }

int CliError::exit_code() const noexcept { return exit_code_; }

void print_usage(std::ostream& out) {
  out << "Usage: holderctl <command>\n"
      << "\n"
      << "Commands:\n"
      << "  token      Print the local daemon bearer token\n"
      << "  mcp        Grant, list or revoke read-only MCP connections\n"
      << "  status     Print local daemon status\n"
      << "  health     Check daemon metadata, process state, token, and HTTP health\n"
      << "  ensure     Make sure a compatible daemon is running, starting it if needed\n"
      << "  start      Start a daemon that stays running until it is stopped\n"
      << "  paths      Print Holder data/config/cache paths\n"
      << "  project    Manage projects; use 'project new <name>' to create one\n"
      << "  projects   List Holder projects; use --json for raw API output\n"
      << "  use        Set the current project by id/name; no args resets to Home\n"
      << "  current    Print the current project\n"
      << "  sync       Inspect Git sync status, configure/test the remote, and push commits\n"
      << "  cards      List root cards in the current project; use --recent for latest\n"
      << "  tags       List project tags or live cards carrying an exact tag\n"
      << "  tag        Add or remove a tag from a live card\n"
      << "  search     Search cards in the current project\n"
      << "  card       Print a card by UUID, UUID prefix, or exact title\n"
      << "  briefing   Find a person and catch up on meetings, promises and sources\n"
      << "  me         Choose who you are in this project and review your Git author details\n"
      << "  contributors  Inspect project commits by person and check sharing access\n"
      << "  history    Inspect project or card history, compare, show, and restore revisions\n"
      << "  milestones List milestones attached to a live card\n"
      << "  milestone  Add, edit, or remove a milestone from a live card\n"
      << "  calendar   List milestone and card activity for a local date/time range\n"
      << "  edit       Open $EDITOR for a card, then save changes\n"
      << "  links      List outgoing links from a card in the current project\n"
      << "  backlinks  List backlinks to a card in the current project\n"
      << "  link       Link one card to another in the current project\n"
      << "  move       Move a card into, before or after another card, or to the top level\n"
      << "  trash      Trash cards and manage trashed cards\n"
      << "  restore    Restore a trashed card in the current project\n"
      << "  repair     Find and fix cards hidden under missing or trashed parents\n"
      << "  new        Create a card in the current project from args or stdin\n"
      << "  append     Append text/stdin to a card in the current project\n"
      << "  resource   Manage resources in the current project\n"
      << "  translation  Manage the Primary language and local translation packs\n"
      << "  ocr          List or install local OCR packs\n"
      << "  ai           Stream AI runs and manage cloud provider sign-in\n"
      << "  github       Sign in to GitHub and manage who can work on a shared project\n"
      << "  recovery-token  Export or import encrypted project recovery tokens\n"
      << "  openapi    Open local Swagger/OpenAPI docs; use --url to print the URL\n"
      << "  reindex    Rebuild the daemon search index from the local database\n"
      << "  database   Manage the local projection; use 'database rebuild [--dry-run]'\n"
      << "  restart    Restart the local daemon and rotate its bearer token\n"
      << "  logs       Print daemon logs; use --follow to tail or --path for the file path\n"
      << "  version    Print holderctl version\n";
}

bool json_output_requested(int argc, char* argv[]) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
    if (option == "--") break;
    if (option == "--json") return true;
  }
  return false;
}

void print_cli_error(std::ostream& out, const std::exception& error, bool json_output) {
  if (!json_output) {
    out << "holderctl: " << error.what() << "\n";
    return;
  }

  nlohmann::json payload = {
      {"ok", false},
      {"error", {{"code", "cli_error"}, {"message", error.what()}}}, // LCOV_EXCL_LINE
  };
  if (const auto* cli_error = dynamic_cast<const CliError*>(&error)) {
    payload["error"]["code"] = cli_error->code();
    payload["error"]["message"] = cli_error->message();
    if (!cli_error->details().empty()) {
      payload["error"]["details"] = cli_error->details();
    }
  }
  out << payload.dump(2) << "\n";
}

bool is_process_running(int pid) {
  if (pid <= 0) return false;
#ifdef _WIN32
  return true;
#else
  if (::kill(pid, 0) == 0) return true;
  return errno == EPERM; // LCOV_EXCL_LINE: depends on host process ownership/permissions.
#endif
}

#ifndef _WIN32
void require_secure_file(const std::filesystem::path& path) {
  struct stat file_stat {};
  if (::lstat(path.c_str(), &file_stat) != 0) {
    throw std::runtime_error("Cannot inspect token file: " + path.string());
  }
  if (S_ISLNK(file_stat.st_mode)) {
    throw std::runtime_error("Refusing token file symlink: " + path.string());
  }
  if (!S_ISREG(file_stat.st_mode)) {
    throw std::runtime_error("Token file is not a regular file: " + path.string());
  }
  if (file_stat.st_uid != ::geteuid()) { // LCOV_EXCL_LINE: requires a file owned by another user.
    // LCOV_EXCL_START
    throw std::runtime_error("Token file is not owned by the current user: " + path.string());
    // LCOV_EXCL_STOP
  }
  if ((file_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
    throw std::runtime_error("Token file must be readable only by its owner: " + path.string());
  }

  const auto parent = path.parent_path();
  struct stat dir_stat {};
  if (::stat(parent.c_str(), &dir_stat) != 0 ||
      !S_ISDIR(dir_stat.st_mode)) { // LCOV_EXCL_LINE: parent exists for a normal info path.
    // LCOV_EXCL_START
    throw std::runtime_error("Cannot inspect token directory: " + parent.string());
    // LCOV_EXCL_STOP
  }
  if (dir_stat.st_uid !=
      ::geteuid()) { // LCOV_EXCL_LINE: requires a directory owned by another user.
    // LCOV_EXCL_START
    throw std::runtime_error(
        "Token directory is not owned by the current user: " + parent.string()
    );
    // LCOV_EXCL_STOP
  }
  if ((dir_stat.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
    throw std::runtime_error(
        "Token directory must be accessible only by its owner: " + parent.string()
    );
  }
}
#else
void require_secure_file(const std::filesystem::path&) {}
#endif

ServerInfoFile read_server_info(const holder::core::Paths& paths) {
  const auto info_path = paths.info_path();
  std::ifstream in(info_path);
  if (!in.is_open()) {
    throw std::runtime_error("Holder daemon info file not found: " + info_path.string());
  }
  return {
      .path = info_path,
      .json = nlohmann::json::parse(in)
  }; // LCOV_EXCL_LINE: aggregate cleanup.
}

std::string json_string(const nlohmann::json& json, const char* key, const std::string& fallback) {
  if (!json.contains(key) || json.at(key).is_null()) return fallback;
  return json.at(key).get<std::string>();
}

int json_int(const nlohmann::json& json, const char* key, int fallback) {
  if (!json.contains(key) || json.at(key).is_null()) return fallback;
  return json.at(key).get<int>();
}

DaemonConnection read_secure_daemon_connection(const holder::core::Paths& paths) {
  require_secure_file(paths.info_path());
  auto info = read_server_info(paths);
  DaemonConnection connection;
  connection.bind = json_string(info.json, "bind", "127.0.0.1");
  connection.port = json_int(info.json, "port", 11499);
  connection.token = json_string(info.json, "auth_token");
  if (connection.token.empty()) {
    throw std::runtime_error("Holder daemon info file has no auth_token: " + info.path.string());
  }
  connection.info = std::move(info);
  return connection;
}

namespace {

HttpJsonResponse http_request(
    const DaemonConnection& connection,
    boost::beast::http::verb method,
    const std::string& target,
    std::chrono::milliseconds timeout,
    bool limit_answer,
    const std::optional<nlohmann::json>& body
) {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  boost::asio::io_context ioc;
  tcp::resolver resolver(ioc);
  auto endpoints = resolver.resolve(connection.bind, std::to_string(connection.port));

  http::request<http::string_body> req{method, target, 11};
  req.set(http::field::host, connection.bind);
  req.set(http::field::user_agent, "holderctl");
  req.set(http::field::authorization, "Bearer " + connection.token);
  req.keep_alive(false);
  if (body.has_value()) {
    req.set(http::field::content_type, "application/json");
    req.body() = body->dump();
    req.prepare_payload();
  }

  boost::beast::tcp_stream stream(ioc);
  boost::beast::flat_buffer buffer;
  http::response<http::string_body> res;
  boost::system::error_code result;
  // The stream's time limit has no effect on blocking calls, so these are not.
  stream.expires_after(timeout);
  stream.async_connect(endpoints, [&](boost::system::error_code connect_error, const auto&) {
    result = connect_error;
    if (result) return;
    if (!limit_answer) stream.expires_never();
    http::async_write(stream, req, [&](boost::system::error_code write_error, std::size_t) {
      result = write_error;
      if (result) return;
      http::async_read(
          stream,
          buffer,
          res,
          [&](boost::system::error_code read_error, std::size_t) {
            result = read_error;
          }
      );
    });
  });
  ioc.run();
  if (result == boost::beast::error::timeout) {
    throw std::runtime_error(
        "the daemon did not answer within " + std::to_string(timeout.count()) + " ms"
    );
  }
  if (result) throw boost::system::system_error(result);

  boost::system::error_code ec;
  ignore_result(stream.socket().shutdown(tcp::socket::shutdown_both, ec)
  ); // NOLINT(bugprone-unused-return-value)

  return {.status = res.result(), .payload = nlohmann::json::parse(res.body())};
}

} // namespace

HttpJsonResponse http_json_request(
    const DaemonConnection& connection,
    boost::beast::http::verb method,
    const std::string& target,
    std::chrono::seconds timeout,
    const std::optional<nlohmann::json>& body
) {
  return http_request(connection, method, target, timeout, false, body);
}

HttpJsonResponse http_health_request(
    const DaemonConnection& connection,
    std::chrono::milliseconds timeout
) {
  return http_request(
      connection,
      boost::beast::http::verb::get,
      "/health",
      timeout,
      true,
      std::nullopt
  );
}

} // namespace holder::cli
