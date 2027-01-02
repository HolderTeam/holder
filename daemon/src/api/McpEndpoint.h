#pragma once

#include "api/GeneratedRoutes.h"

#include <string>
#include <string_view>

namespace holder::api::mcp {

// Whether an Mcp-Name header names this tool, plainly or as =?base64?…?=.
bool name_matches(std::string_view field, std::string_view name);

struct Access {
  std::string token;
  std::string project_id;
  std::string server_version;
  bool allow_writes = false;
  std::string agent_name = "local-agent";
  bool full_project_access = false;
  bool select_project = false; // Default local read-only access with the REST credential.
  McpConnections* connections = nullptr; // Only available on the default loopback endpoint.
};

GeneratedResponse handle(
    const GeneratedRequest& request,
    boost::asio::ip::tcp::socket& socket,
    const Access& access,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops
);

} // namespace holder::api::mcp
