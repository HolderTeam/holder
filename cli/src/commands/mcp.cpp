#include "commands/Commands.h"

#include "commands/MilestoneDateTime.h"
#include "commands/Support.h"

#include <charconv>
#include <iostream>
#include <string_view>

namespace holder::cli {
namespace {

using nlohmann::json;
namespace http = boost::beast::http;

constexpr auto usage =
    "holderctl mcp grant NAME --project ID [--minutes N | --until-revoked] [--json]\n"
    "holderctl mcp list [--json]\n"
    "holderctl mcp revoke CONNECTION_ID [--json]\n"
    "A grant lasts two hours by default. It prints a secret once. Only give it to a client\n"
    "you trust to read the project and decide where to send the results.\n";

json grant_request(int argc, char* argv[]) {
  if (argc < 6 || std::string_view(argv[3]).starts_with("--")) throw std::invalid_argument(usage);
  std::optional<std::string> project;
  json lifetime = 7200;
  bool chose_time = false;
  for (int i = 4; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--project" && !project && i + 1 < argc) {
      project = argv[++i];
      if (project->empty() || project->starts_with("--")) throw std::invalid_argument(usage);
    } else if (arg == "--minutes" && !chose_time && i + 1 < argc) {
      const std::string_view value = argv[++i];
      int minutes = 0;
      const auto end = value.data() + value.size();
      const auto parsed = std::from_chars(value.data(), end, minutes);
      if (parsed.ec != std::errc{} || parsed.ptr != end || minutes < 1 || minutes > 525600)
        throw std::invalid_argument("Choose between 1 and 525600 minutes.");
      lifetime = minutes * 60;
      chose_time = true;
    } else if (arg == "--until-revoked" && !chose_time) {
      lifetime = nullptr;
      chose_time = true;
    } else {
      throw std::invalid_argument(usage);
    }
  }
  if (!project) throw std::invalid_argument(usage);
  return {{"name", argv[3]}, {"project_id", *project}, {"expires_in_seconds", lifetime}};
}

void describe(std::ostream& out, const json& connection) {
  const auto& expiry = connection.at("expires_at");
  out << json_string(connection, "connection_id") << "  "
      << printable(json_string(connection, "name")) << "  "
      << printable(json_string(connection, "project_id")) << "  read only  "
      << (expiry.is_null() ? "until revoked"
                           : "until " + format_milestone_when(expiry.get<long long>(), false))
      << '\n';
}

} // namespace

int command_mcp(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc < 3 || std::string_view(argv[2]) == "--help") {
    std::cout << usage;
    return 0;
  }
  const bool as_json = std::string_view(argv[argc - 1]) == "--json";
  if (as_json) --argc;
  const std::string_view action = argv[2];
  const std::string path = "/mcp/connections";
  json reply;
  if (action == "grant") {
    reply = card_api_request(
        paths,
        http::verb::post,
        path,
        grant_request(argc, argv),
        http::status::created
    );
  } else if (action == "list" && argc == 3) {
    reply = card_api_request(paths, http::verb::get, path);
  } else if (action == "revoke" && argc == 4 && *argv[3]) {
    reply =
        card_api_request(paths, http::verb::delete_, path + "/" + url_encode_component(argv[3]));
  } else {
    throw std::invalid_argument(usage);
  }
  const auto& data = reply.at("data");
  if (as_json) {
    std::cout << reply.dump() << '\n';
  } else if (action == "grant") {
    describe(std::cerr, data.at("connection"));
    std::cerr << "Keep this token private. It is shown only once.\n";
    std::cout << data.at("token").get<std::string>() << '\n';
  } else {
    const auto& connections = data.at("connections");
    if (connections.empty()) std::cout << "No active MCP connections.\n";
    for (const auto& connection : connections)
      describe(std::cout, connection);
  }
  return 0;
}

} // namespace holder::cli
