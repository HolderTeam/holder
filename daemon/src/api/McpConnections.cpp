#include "api/McpConnections.h"

#include "api/McpDigest.h"
#include "api/generated/DaemonJson.h"
#include "identity/Uuid.h"
#include "platform/Fs.h"
#include "platform/ServerInfo.h"
#include "project/ProjectRepo.h"

#include <openssl/crypto.h>

#include <algorithm>
#include <utility>

namespace holder::api {
namespace {

struct Entry {
  McpConnection connection;
  std::string digest;
};

constexpr std::size_t max_connections = 64;
constexpr std::string_view token_prefix = "holder_mcp_";

McpConnections& require_connections(McpConnections* connections) {
  if (!connections) throw McpUnavailable("Named connections need the default local MCP endpoint.");
  return *connections;
}

std::vector<Entry> load(const std::filesystem::path& file, long long now) {
  try {
    const holder::core::RealFs fs;
    if (!fs.exists(file)) return {};
    const auto saved = nlohmann::json::parse(fs.read_file(file));
    const auto& rows = saved.at("connections");
    if (saved.at("version") != 1 || !rows.is_array() || rows.size() > max_connections)
      throw std::runtime_error("Invalid connection list.");
    std::vector<Entry> entries;
    for (const auto& row : rows) {
      auto connection = daemon_json::decode<McpConnection>(row.at("connection"));
      auto digest = row.at("digest").get<std::string>();
      if (connection.access != "read_only" || connection.project_id.empty() ||
          connection.project_id.find('\0') != std::string::npos ||
          connection.connection_id.empty() || digest.size() != 64)
        throw std::runtime_error("Invalid connection.");
      if (!connection.expires_at || now < *connection.expires_at)
        entries.push_back({std::move(connection), std::move(digest)});
    }
    return entries;
  } catch (const std::exception&) {
    throw McpUnavailable("Could not read this device's MCP connections.");
  }
}

void save(const std::filesystem::path& file, const std::vector<Entry>& entries) {
  try {
    auto rows = nlohmann::json::array();
    for (const auto& entry : entries)
      rows.push_back(
          {{"connection", daemon_json::encode(entry.connection)}, {"digest", entry.digest}}
      );
    const nlohmann::json saved = {{"version", 1}, {"connections", std::move(rows)}};
    holder::core::RealFs{}.write_file(file, saved.dump());
  } catch (const std::exception&) {
    throw McpUnavailable("Could not save this device's MCP connections.");
  }
}

McpConnectionList describe(std::vector<Entry> entries) {
  McpConnectionList result;
  for (auto& entry : entries)
    result.connections.push_back(std::move(entry.connection));
  return result;
}

} // namespace

McpConnections::McpConnections(std::filesystem::path file, std::function<long long()> now)
    : file_(std::move(file)),
      now_(std::move(now)) {}

std::optional<McpConnection> McpConnections::authenticate(std::string_view token) {
  if (!token.starts_with(token_prefix) || token.size() != token_prefix.size() + 64) return {};
  const auto digest = mcp::sha256_hex(token);
  const std::lock_guard lock(mutex_);
  for (const auto& entry : load(file_, now_())) {
    if (CRYPTO_memcmp(entry.digest.data(), digest.data(), digest.size()) == 0)
      return entry.connection;
  }
  return {};
}

IssuedMcpConnection McpConnections::issue(NewMcpConnection request) {
  if (request.name.find_first_not_of(' ') == std::string::npos ||
      std::ranges::any_of(request.name, [](unsigned char c) {
        return c < 32 || c == 127;
      }))
    throw std::invalid_argument("Choose a name without control characters.");
  const auto duration = request.expires_in_seconds;
  if (duration && (*duration < 1 || *duration > 31536000))
    throw std::invalid_argument("Choose a lifetime between one second and one year.");
  const std::lock_guard lock(mutex_);
  const auto now = now_();
  auto entries = load(file_, now);
  if (entries.size() >= max_connections)
    throw std::invalid_argument("Revoke an existing connection before adding another.");
  McpConnection connection{
      holder::identity::uuid_v4(),
      std::move(request.name),
      std::move(request.project_id),
      "read_only",
      now,
      std::nullopt
  };
  if (duration) connection.expires_at = now + *duration;
  auto token = std::string(token_prefix) + holder::core::generate_auth_token(32);
  entries.push_back({connection, mcp::sha256_hex(token)});
  save(file_, entries);
  return {std::move(connection), std::move(token)};
}

McpConnectionList McpConnections::list() {
  const std::lock_guard lock(mutex_);
  return describe(load(file_, now_()));
}

McpConnectionList McpConnections::revoke(std::string_view connection_id) {
  const std::lock_guard lock(mutex_);
  auto entries = load(file_, now_());
  std::erase_if(entries, [&](const Entry& entry) {
    return entry.connection.connection_id == connection_id;
  });
  save(file_, entries);
  return describe(std::move(entries));
}

McpConnectionList list_mcp_connections(McpConnections* connections) {
  return require_connections(connections).list();
}

IssuedMcpConnection create_mcp_connection(
    holder::platform::Db& db,
    McpConnections* connections,
    NewMcpConnection request
) {
  auto& active = require_connections(connections);
  if (request.project_id.find('\0') != std::string::npos ||
      !holder::project::ProjectRepo(db).get(request.project_id))
    throw McpProjectNotFound("Choose an existing project.");
  return active.issue(std::move(request));
}

McpConnectionList revoke_mcp_connection(McpConnections* connections, std::string connection_id) {
  return require_connections(connections).revoke(connection_id);
}

} // namespace holder::api
