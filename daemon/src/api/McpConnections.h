#pragma once

#include "api/generated/DaemonTypes.h"

#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace holder::api {

struct McpUnavailable : std::runtime_error {
  using std::runtime_error::runtime_error;
};
struct McpProjectNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// One per local daemon. Both the owner routes and MCP workers use the same lock. No
// credential or approval travels in a project, and a bridge never owns a cached grant.
class McpConnections {
 public:
  explicit McpConnections(std::filesystem::path file, std::function<long long()> now);
  std::optional<McpConnection> authenticate(std::string_view token);
  IssuedMcpConnection issue(NewMcpConnection request);
  McpConnectionList list();
  McpConnectionList revoke(std::string_view connection_id);

 private:
  std::filesystem::path file_;
  std::function<long long()> now_;
  std::mutex mutex_;
};

} // namespace holder::api
