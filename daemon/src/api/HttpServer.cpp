#include "api/HttpServer.h"

#include "api/Bye.h"
#include "api/Listener.h"
#include "auth/chadjeopardy/SessionManager.h"
#include "core/ActivityTracker.h"
#include "platform/Paths.h"

#include <boost/beast/http.hpp>

#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>
#include <utility>

namespace holder::api {
namespace {

namespace http = boost::beast::http;

} // namespace

ByeResponse say_goodbye() {
  holder::core::activity().say_goodbye();
  return {true};
}

HttpServer::HttpServer(
    std::string bind,
    unsigned short port,
    holder::platform::Db& db,
    std::string auth_token,
    holder::card::CardStore* card_store,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* runner_registry,
    holder::api::ConcurrencyProfile concurrency,
    std::optional<mcp::Access> mcp_access,
    TranslationPreviewJobs* translation_jobs,
    github::GitHubSharing* github_sharing,
    home::DeviceInvitations* device_invitations,
    scripts::PythonInstall* script_python
)
    : bind_(std::move(bind)),
      port_(port),
      db_(db),
      auth_token_(std::move(auth_token)),
      runner_registry_(runner_registry),
      secret_store_(holder::privacy::make_default_secret_store(
          holder::core::Paths::resolve("holder").server_dir()
      )),
      card_store_(card_store),
      fts_(fts),
      git_ops_(git_ops),
      concurrency_(concurrency),
      mcp_access_(std::move(mcp_access)),
      translation_jobs_(translation_jobs),
      github_sharing_(github_sharing),
      device_invitations_(device_invitations),
      script_python_(script_python) {}

HttpServer::~HttpServer() = default;

HttpServer::BoundInfo HttpServer::start() {
  started_at_ = std::chrono::steady_clock::now();
  boost::system::error_code bind_error;
  const auto address = boost::asio::ip::make_address(bind_, bind_error);
  if (!bind_error && address.is_loopback()) {
    provider_sessions_ = std::make_unique<auth::chadjeopardy::SessionManager>(
        auth::chadjeopardy::SessionStore(
            holder::core::Paths::resolve("holder").server_dir(),
            *secret_store_
        )
    );
  }
  listener_ = std::make_unique<Listener>(
      bind_,
      port_,
      db_,
      auth_token_,
      started_at_,
      card_store_,
      fts_, // LCOV_EXCL_LINE
      secret_store_.get(),
      git_ops_,
      runner_registry_,
      concurrency_,
      mcp_access_ ? &*mcp_access_ : nullptr,
      translation_jobs_,
      provider_sessions_.get(),
      github_sharing_,
      device_invitations_,
      script_python_
  );
  const auto bound = listener_->start();
  return BoundInfo{bound.bind, bound.port};
}

void HttpServer::run(const holder::core::SignalHandler& signals) {
  if (!listener_) {
    throw std::runtime_error("HttpServer::start must be called before run.");
  }
  listener_->run(signals);
}

void HttpServer::stop() {
  if (listener_) {
    listener_->stop();
  }
}

std::size_t HttpServer::open_stream_count() {
  return listener_ ? listener_->open_stream_count() : 0;
}

} // namespace holder::api
