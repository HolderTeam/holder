#pragma once

#include "api/support/EventService.h"
#include "card/CardStore.h"
#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "llm/RunnerRegistry.h"
#include "platform/Db.h"
#include "privacy/SecretStore.h"

#include <boost/asio.hpp>
#include <boost/beast/http.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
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

namespace holder::api {

class TranslationPreviewJobs;
class TagAssignments;

namespace mcp {
struct Access;
}

class Session {
 public:
  using tcp = boost::asio::ip::tcp;
  using Request = boost::beast::http::request<boost::beast::http::string_body>;
  using Response = boost::beast::http::response<boost::beast::http::string_body>;
  struct IoHandle {
    std::function<void()> cancel;
  };
  using IoHandlePtr = std::shared_ptr<IoHandle>;
  using SocketHook = std::function<void(const IoHandlePtr&)>;

  enum class RequestLane : std::uint8_t {
    Save,
    Foreground,
    Sync,
    Model,
    Background,
    Derived,
  };

  struct PreparedRequest {
    tcp::socket socket;
    Request req;
    std::chrono::steady_clock::time_point request_started;
    std::string path;
    std::string query_string;
    RequestLane lane = RequestLane::Foreground;
  };

  struct PreparedResponse {
    tcp::socket socket;
    Request req;
    Response res;
    std::chrono::steady_clock::time_point request_started;
    RequestLane lane = RequestLane::Foreground;
    std::optional<boost::beast::http::response<boost::beast::http::file_body>> file = std::nullopt;
  };

  Session(
      tcp::socket socket,
      holder::platform::Db& db,
      const std::string& auth_token,
      std::chrono::steady_clock::time_point started_at,
      holder::card::CardStore* card_store,
      holder::index::FtsIndexer* fts,
      holder::privacy::SecretStore* secret_store = nullptr,
      holder::git::GitOps* git_ops = nullptr,
      holder::llm::RunnerRegistry* runner_registry = nullptr,
      holder::api::support::EventService* events = nullptr,
      const mcp::Access* mcp_access = nullptr,
      TranslationPreviewJobs* translation_jobs = nullptr,
      auth::chadjeopardy::SessionManager* provider_sessions = nullptr,
      github::GitHubSharing* github_sharing = nullptr,
      home::DeviceInvitations* device_invitations = nullptr,
      scripts::PythonInstall* script_python = nullptr,
      holder::ai::NudgeWording* nudge_wording = nullptr,
      TagAssignments* tag_assignments = nullptr
  );
  Session(
      PreparedRequest prepared,
      holder::platform::Db& db,
      const std::string& auth_token,
      std::chrono::steady_clock::time_point started_at,
      holder::card::CardStore* card_store,
      holder::index::FtsIndexer* fts,
      holder::privacy::SecretStore* secret_store = nullptr,
      holder::git::GitOps* git_ops = nullptr,
      holder::llm::RunnerRegistry* runner_registry = nullptr,
      holder::api::support::EventService* events = nullptr,
      const mcp::Access* mcp_access = nullptr,
      TranslationPreviewJobs* translation_jobs = nullptr,
      auth::chadjeopardy::SessionManager* provider_sessions = nullptr,
      github::GitHubSharing* github_sharing = nullptr,
      home::DeviceInvitations* device_invitations = nullptr,
      scripts::PythonInstall* script_python = nullptr,
      holder::ai::NudgeWording* nudge_wording = nullptr,
      TagAssignments* tag_assignments = nullptr
  );

  void run();
  static std::optional<PreparedRequest> prepare_request(
      tcp::socket socket,
      const SocketHook& on_io_start = {},
      const SocketHook& on_io_done = {}
  );
  std::optional<PreparedResponse> execute();
  static void write_prepared_response(
      PreparedResponse prepared,
      const SocketHook& on_io_start = {},
      const SocketHook& on_io_done = {}
  );
  static const char* lane_name(RequestLane lane);

 private:
  bool ensure_request_loaded();
  std::optional<PreparedResponse> process_loaded_request();
  static RequestLane classify_request_lane(const Request& req, const std::string& path);

  tcp::socket socket_;
  holder::platform::Db& db_;
  const std::string& auth_token_;
  std::chrono::steady_clock::time_point started_at_;
  holder::card::CardStore* card_store_ = nullptr;
  holder::index::FtsIndexer* fts_ = nullptr;
  holder::privacy::SecretStore* secret_store_ = nullptr;
  holder::git::GitOps* git_ops_ = nullptr;
  holder::llm::RunnerRegistry* runner_registry_ = nullptr;
  holder::api::support::EventService* events_ = nullptr;
  const mcp::Access* mcp_access_;
  TranslationPreviewJobs* translation_jobs_;
  auth::chadjeopardy::SessionManager* provider_sessions_;
  github::GitHubSharing* github_sharing_;
  home::DeviceInvitations* device_invitations_;
  scripts::PythonInstall* script_python_;
  holder::ai::NudgeWording* nudge_wording_;
  TagAssignments* tag_assignments_;
  Request req_;
  std::chrono::steady_clock::time_point request_started_;
  std::string path_;
  std::string query_string_;
  bool has_loaded_request_ = false;
};

} // namespace holder::api
