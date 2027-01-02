#pragma once

#include "api/ConcurrencyProfile.h"
#include "api/McpEndpoint.h"
#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "llm/RunnerRegistry.h"
#include "platform/Db.h"
#include "platform/Signal.h"
#include "privacy/SecretStore.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace holder::auth::chadjeopardy {
class SessionManager;
}

namespace holder::card {
class CardStore;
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

class Listener;
class TranslationPreviewJobs;

class HttpServer {
 public:
  struct BoundInfo {
    std::string bind;
    unsigned short port = 0;
  };

  HttpServer(
      std::string bind,
      unsigned short port,
      holder::platform::Db& db,
      std::string auth_token,
      holder::card::CardStore* card_store,
      holder::index::FtsIndexer* fts,
      holder::git::GitOps* git_ops = nullptr,
      holder::llm::RunnerRegistry* runner_registry = nullptr,
      holder::api::ConcurrencyProfile concurrency = {},
      std::optional<mcp::Access> mcp_access = std::nullopt,
      TranslationPreviewJobs* translation_jobs = nullptr,
      github::GitHubSharing* github_sharing = nullptr,
      home::DeviceInvitations* device_invitations = nullptr,
      scripts::PythonInstall* script_python = nullptr
  );
  ~HttpServer();

  BoundInfo start();
  void run(const holder::core::SignalHandler& signals);
  void stop();
  // Open event streams; the daemon counts clients that are subscribed as present.
  std::size_t open_stream_count();

 private:
  std::string bind_;
  unsigned short port_;
  holder::platform::Db& db_;
  std::string auth_token_;
  std::chrono::steady_clock::time_point started_at_;
  holder::llm::RunnerRegistry* runner_registry_ = nullptr;
  std::unique_ptr<holder::privacy::SecretStore> secret_store_;
  holder::card::CardStore* card_store_ = nullptr;
  holder::index::FtsIndexer* fts_ = nullptr;
  holder::git::GitOps* git_ops_ = nullptr;
  holder::api::ConcurrencyProfile concurrency_;
  std::optional<mcp::Access> mcp_access_;
  TranslationPreviewJobs* translation_jobs_;
  github::GitHubSharing* github_sharing_;
  home::DeviceInvitations* device_invitations_;
  scripts::PythonInstall* script_python_;
  std::unique_ptr<auth::chadjeopardy::SessionManager> provider_sessions_;
  std::unique_ptr<Listener> listener_;
};

} // namespace holder::api
