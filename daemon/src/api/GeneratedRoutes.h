#pragma once

#include "api/support/StreamServer.h"

#include <boost/beast/http.hpp>

#include <chrono>
#include <functional>
#include <optional>
#include <string>

namespace holder::ai {
class NudgeWording;
}

namespace holder::auth::chadjeopardy {
class SessionManager;
}

namespace holder::github {
struct GitHubSharing;
}
namespace holder::home {
class DeviceInvitations;
}
namespace holder::scripts {
class PythonInstall;
}

namespace holder::platform {
class Db;
}
namespace holder::llm {
class RunnerRegistry;
}
namespace holder::index {
class FtsIndexer;
}
namespace holder::privacy {
class SecretStore;
}
namespace holder::git {
class GitOps;
}
namespace holder::card {
class CardStore;
}
namespace holder::api::support {
class EventService;
}

namespace holder::api {

class TranslationPreviewJobs;
class TagAssignments;
class McpConnections;

using GeneratedRequest = boost::beast::http::request<boost::beast::http::string_body>;
using GeneratedResponse = boost::beast::http::response<boost::beast::http::string_body>;
using GeneratedFileResponse = boost::beast::http::response<boost::beast::http::file_body>;

// Whether this request may reach a public operation without a bearer token.
bool is_public_generated_route(const GeneratedRequest& req);

// Returns false only when no generated operation matches the request. A route the daemon
// writes itself, such as an event stream, leaves res alone and its server in *stream.
// A file download can prepare a response and leave its transfer to the session writer.
bool dispatch_generated_routes(
    const GeneratedRequest& req,
    GeneratedResponse& res,
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry = nullptr,
    holder::index::FtsIndexer* fts = nullptr,
    holder::privacy::SecretStore* secret_store = nullptr,
    holder::git::GitOps* git_ops = nullptr,
    std::function<std::string()> uuid_v4 = {},
    std::chrono::steady_clock::time_point started_at = {},
    holder::card::CardStore* card_store = nullptr,
    holder::api::support::EventService* events = nullptr,
    support::StreamServer* stream = nullptr,
    boost::asio::ip::tcp::socket* socket = nullptr,
    std::optional<GeneratedFileResponse>* file = nullptr,
    TranslationPreviewJobs* translation_jobs = nullptr,
    auth::chadjeopardy::SessionManager* provider_sessions = nullptr,
    github::GitHubSharing* github_sharing = nullptr,
    home::DeviceInvitations* device_invitations = nullptr,
    scripts::PythonInstall* script_python = nullptr,
    holder::ai::NudgeWording* nudge_wording = nullptr,
    TagAssignments* tag_assignments = nullptr,
    McpConnections* mcp_connections = nullptr
);

} // namespace holder::api
