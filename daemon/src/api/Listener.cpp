#include "api/Listener.h"
#include "api/AssetImportWrite.h"

#include "api/Contract.h"
#include "api/TranslationPreviewJobs.h"
#include "api/support/HttpResponses.h"
#include "auth/chadjeopardy/SessionManager.h"
#include "core/ActivityTracker.h"
#include "core/ShownProject.h"
#include "extraction/PdfExtractionWorker.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "github/GitHubSharing.h"
#include "github/SignInCredentials.h"
#include "platform/ThreadPriority.h"
#include "translation/BackgroundPdfTranslation.h"
#include "translation/LanguageDetection.h"

#include <boost/beast/http.hpp>
#include <memory>
#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#endif

namespace holder::api {
namespace {

namespace http = boost::beast::http;

constexpr auto kPollDelay = std::chrono::milliseconds(50);
constexpr std::size_t kMaxPendingAcceptedSockets = 64;
constexpr std::size_t kMaxPreparedRequestsPerLane = 64;

template <typename T> void ignore_result(T&&) noexcept {}

void set_bind_options(boost::asio::ip::tcp::acceptor& acceptor, boost::system::error_code& ec) {
#ifdef _WIN32
  const int enabled = 1;
  if (::setsockopt(
          acceptor.native_handle(),
          SOL_SOCKET,
          SO_EXCLUSIVEADDRUSE,
          reinterpret_cast<const char*>(&enabled),
          sizeof(enabled)
      ) == SOCKET_ERROR) {
    ec = boost::system::error_code(::WSAGetLastError(), boost::asio::error::get_system_category());
    return;
  }
  ec.clear();
#else
  ignore_result(acceptor.set_option(boost::asio::socket_base::reuse_address(true), ec)
  ); // NOLINT(bugprone-unused-return-value)
#endif
}

// Queue contract:
// - accepted sockets wait here for request read/parse/classification
// - save_queue: highest priority card-write work only
// - foreground_queue: user-visible non-save work
// - sync_queue: pulls, pushes and syncs, which other people on the project wait for
// - model_queue: AI runs
// - background_queue: links/backlinks, nudges, and other best-effort work
// - response_queue: completed non-streaming responses waiting for socket write
//
// Admission rules:
// - accepted sockets are dropped when the ingress queue is full
// - prepared requests receive 503 when their target lane queue is full
// - reserved save workers consume save_queue only, one at a time for each project: its saves run in
//   the order they came, and a project that is locked holds up no other
// - general workers consume foreground_queue, then background_queue
// - background work holds at most background_limit general workers, so the others are always
//   there for foreground work: a job that has started keeps its worker until it is done
// - sync workers consume sync_queue only, one at a time for each project
// - model workers consume model_queue only; nudges are saved without a model, and one thread of
//   their own asks it for better wording
// - background work never runs on reserved save workers
// - derived workers consume derived_queue only, at low priority, and derived work in core stops
//   between pieces while a save is queued or running
//
// Initial worker counts stay conservative until more shared subsystems are audited.

// Core's view of this listener's saves, for derived work to give way to.
class ListenerUserWork final : public holder::contract::UserWork {
 public:
  explicit ListenerUserWork(const Listener& listener)
      : listener_(listener) {}
  bool waiting() override { return listener_.user_work_waiting(); }

 private:
  const Listener& listener_;
};

bool client_disconnected(Session::tcp::socket& socket) {
  if (!socket.is_open()) {
    return true; // LCOV_EXCL_LINE
  }

  boost::system::error_code ec;
  const bool was_non_blocking = socket.non_blocking();
  ignore_result(socket.non_blocking(true, ec)); // NOLINT(bugprone-unused-return-value)
  if (ec) {
    return false; // LCOV_EXCL_LINE
  }

  std::array<char, 1> buf{};
  const auto received =
      socket.receive(boost::asio::buffer(buf), boost::asio::socket_base::message_peek, ec);

  boost::system::error_code restore_ec;
  ignore_result(socket.non_blocking(was_non_blocking, restore_ec)
  ); // NOLINT(bugprone-unused-return-value)

  if (!ec) {
    return received == 0; // LCOV_EXCL_LINE
  }
  if (ec == boost::asio::error::would_block || ec == boost::asio::error::try_again) {
    return false;
  }
  return ec == boost::asio::error::eof || ec == boost::asio::error::connection_reset ||
         ec == boost::asio::error::bad_descriptor; // LCOV_EXCL_LINE
} // LCOV_EXCL_LINE

bool should_drop_stale_background_request(Session::PreparedRequest& prepared) {
  if (prepared.lane != Session::RequestLane::Background &&
      prepared.lane != Session::RequestLane::Sync && prepared.lane != Session::RequestLane::Model) {
    return false;
  }
  return client_disconnected(prepared.socket);
}

void drop_stale_request(Session::PreparedRequest& prepared) {
  spdlog::info( // LCOV_EXCL_LINE: spdlog macro expansion retains an unexecuted duplicate.
      "dropping stale background request before execution: lane={} target={}",
      Session::lane_name(prepared.lane),
      std::string(prepared.req.target())
  );
  boost::system::error_code close_ec;
  ignore_result(prepared.socket.shutdown(Session::tcp::socket::shutdown_both, close_ec)
  ); // NOLINT(bugprone-unused-return-value)
  ignore_result(prepared.socket.close(close_ec)); // NOLINT(bugprone-unused-return-value)
}

void reject_prepared_request(
    Session::PreparedRequest prepared,
    http::status status,
    const std::string& code,
    const std::string& message
) {
  boost::system::error_code ec;
  auto res = support::error_response(status, code, message);
  http::write(prepared.socket, res, ec); // NOLINT(bugprone-unused-return-value)
  ignore_result(prepared.socket.shutdown(Session::tcp::socket::shutdown_send, ec)
  ); // NOLINT(bugprone-unused-return-value)
}

// The project a card route is in: "/projects/{project_id}/cards...".
std::string project_of(std::string_view path) {
  constexpr std::string_view projects = "/projects/";
  if (path.starts_with(projects)) path.remove_prefix(projects.size());
  return std::string(path.substr(0, path.find('/')));
}

// What only one request may be doing at a time, or nothing.
std::string turn_of(const Session::PreparedRequest& prepared) {
  if (prepared.lane == Session::RequestLane::Save) return "save " + project_of(prepared.path);
  if (prepared.lane == Session::RequestLane::Sync) return "sync " + project_of(prepared.path);
  return "";
}

struct WorkerContext {
  holder::platform::Db db;
  // Each worker has its own, as it has its own database connection: one is locked for as long as
  // it is on the network, and a shared one would make every save wait for a slow sync.
  std::unique_ptr<holder::git::GitOps> own_git_ops;
  holder::git::GitOps* git_ops = nullptr;
  std::unique_ptr<holder::index::FtsIndexer> fts;
  std::unique_ptr<holder::card::CardStore> card_store;
  std::unique_ptr<holder::llm::RunnerRegistry> runner_registry;
};

WorkerContext make_worker_context(
    holder::platform::Db& root_db,
    holder::index::FtsIndexer* root_fts,
    holder::card::CardStore* root_card_store,
    holder::llm::RunnerRegistry* root_runner_registry,
    std::unique_ptr<holder::git::GitOps> own_git_ops,
    holder::git::GitOps* shared_git_ops,
    const holder::core::SerialExecutor* ai_runtime_executor
) {
  WorkerContext context;
  context.own_git_ops = std::move(own_git_ops);
  context.git_ops = context.own_git_ops ? context.own_git_ops.get() : shared_git_ops;
  context.db.open(root_db.path(), holder::platform::DbOpen::ExistingOnly);

  if (root_fts != nullptr) {
    context.fts = std::make_unique<holder::index::FtsIndexer>(context.db);
  }
  if (root_card_store != nullptr) {
    context.card_store = std::make_unique<holder::card::CardStore>(
        context.db,
        context.fts.get(),
        nullptr,
        context.git_ops
    );
  }

  holder::llm::RunnerClient* auto_local_client = nullptr;
  if (root_runner_registry != nullptr) {
    auto_local_client = root_runner_registry->get_client(
        holder::llm::RunnerRegistry::kAutoLocalRunnerId
    );
    context.runner_registry = std::make_unique<holder::llm::RunnerRegistry>(
        &context.db,
        auto_local_client,
        ai_runtime_executor
    );
  }

  return context;
} // LCOV_EXCL_LINE

void track_socket(
    std::mutex& mutex,
    std::unordered_set<Session::IoHandlePtr>& sockets,
    const Session::IoHandlePtr& socket
) {
  std::lock_guard<std::mutex> lock(mutex);
  if (socket != nullptr) {
    sockets.insert(socket);
  }
}

void untrack_socket(
    std::mutex& mutex,
    std::unordered_set<Session::IoHandlePtr>& sockets,
    const Session::IoHandlePtr& socket
) {
  std::lock_guard<std::mutex> lock(mutex);
  if (socket != nullptr) {
    sockets.erase(socket);
  }
}

} // namespace

Listener::Listener(
    std::string bind,
    unsigned short port,
    holder::platform::Db& db,
    const std::string& auth_token,
    std::chrono::steady_clock::time_point started_at,
    holder::card::CardStore* card_store,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* runner_registry,
    holder::api::ConcurrencyProfile concurrency,
    const mcp::Access* mcp_access,
    TranslationPreviewJobs* translation_jobs,
    auth::chadjeopardy::SessionManager* provider_sessions,
    github::GitHubSharing* github_sharing,
    home::DeviceInvitations* device_invitations,
    scripts::PythonInstall* script_python
)
    : acceptor_(ioc_),
      bind_(std::move(bind)),
      port_(port),
      db_(db),
      auth_token_(auth_token),
      started_at_(started_at),
      card_store_(card_store),
      fts_(fts),
      secret_store_(secret_store),
      git_ops_(git_ops),
      runner_registry_(runner_registry),
      concurrency_(concurrency),
      mcp_access_(mcp_access),
      translation_jobs_(translation_jobs),
      provider_sessions_(provider_sessions),
      github_sharing_(github_sharing),
      device_invitations_(device_invitations),
      script_python_(script_python) {}

Listener::BoundInfo Listener::start() {
  boost::system::error_code ec;
  const auto address = boost::asio::ip::make_address(bind_, ec);
  if (ec) {
    throw std::runtime_error("Invalid bind address: " + bind_ + " (" + ec.message() + ")");
  }

  if (mcp_access_ && !address.is_loopback()) {
    throw std::invalid_argument("MCP requires a loopback bind address.");
  }

  tcp::endpoint endpoint(address, port_);
  ignore_result(acceptor_.open(endpoint.protocol(), ec)); // NOLINT(bugprone-unused-return-value)
  if (ec) throw std::runtime_error("acceptor.open failed: " + ec.message());

  set_bind_options(acceptor_, ec);
  if (ec) throw std::runtime_error("acceptor.set_option failed: " + ec.message());

  ignore_result(acceptor_.bind(endpoint, ec)); // NOLINT(bugprone-unused-return-value)
  if (ec) throw std::runtime_error("acceptor.bind failed: " + ec.message());

  ignore_result(acceptor_.listen(boost::asio::socket_base::max_listen_connections, ec)
  ); // NOLINT(bugprone-unused-return-value)
  if (ec) throw std::runtime_error("acceptor.listen failed: " + ec.message());

  ignore_result(acceptor_.non_blocking(true, ec)); // NOLINT(bugprone-unused-return-value)
  if (ec) throw std::runtime_error("acceptor.non_blocking failed: " + ec.message());

  const auto bound = acceptor_.local_endpoint(ec);
  if (ec) throw std::runtime_error("acceptor.local_endpoint failed: " + ec.message());

  return BoundInfo{bound.address().to_string(), bound.port()};
}

void Listener::run(const holder::core::SignalHandler& signals) {
  stop_requested_.store(false);
  ioc_.restart();
  git_executor_.reset();
  executor_git_ops_.reset();
  ai_runtime_executor_.reset();
  shared_git_ops_ = nullptr;

  if (git_ops_ != nullptr) {
    // An adapter the caller supplied is the only one there is, so the workers take turns with it.
    git_executor_ = std::make_unique<holder::core::SerialExecutor>("request-git", 16);
    executor_git_ops_ = std::make_unique<holder::git::ExecutorGitOps>(*git_ops_, *git_executor_);
    shared_git_ops_ = executor_git_ops_.get();
  }
  if (runner_registry_ != nullptr) {
    ai_runtime_executor_ = std::make_unique<holder::core::SerialExecutor>("request-ai-runtime", 16);
  }

  std::shared_ptr<holder::extraction::PdfExtractionWorker> pdf_extractions;
  if (secret_store_ && (card_store_ != nullptr || git_ops_ != nullptr)) {
    try {
      pdf_extractions = std::make_shared<holder::extraction::PdfExtractionWorker>(
          db_.path(),
          *secret_store_,
          runner_registry_
              ? runner_registry_->share_client(holder::llm::RunnerRegistry::kAutoLocalRunnerId)
              : nullptr
      );
    } catch (const std::system_error& error) {
      spdlog::warn("Could not start the PDF extraction worker: {}", error.what());
    }
  }
  nudge_wording_.reset();
  if (runner_registry_ != nullptr) {
    try {
      nudge_wording_ = std::make_unique<holder::ai::NudgeWording>(
          db_.path(),
          runner_registry_->share_client(holder::llm::RunnerRegistry::kAutoLocalRunnerId)
      );
    } catch (const std::system_error& error) {
      spdlog::warn("Could not start the nudge wording worker: {}", error.what());
    }
  }
  std::shared_ptr<holder::translation::BackgroundPdfTranslation> pdf_translations;
  if (translation_jobs_ && translation_jobs_->automatic_translation_enabled() &&
      holder::translation::source_language_detection_enabled()) {
    try {
      pdf_translations = std::make_shared<holder::translation::BackgroundPdfTranslation>(
          db_.path(),
          *translation_jobs_
      );
    } catch (const std::system_error& error) {
      spdlog::warn("Could not start the background PDF translation worker: {}", error.what());
    }
  }
  {
    std::lock_guard lock(event_service_mutex_);
    events_ = std::make_shared<holder::api::support::EventService>(
        db_.path(),
        [worker = std::weak_ptr(pdf_extractions)](std::optional<std::string> resource_id) {
          if (const auto active = worker.lock()) {
            if (resource_id) {
              active->resource_changed(std::move(*resource_id));
            } else {
              active->discover();
            }
          }
        },
        [worker = std::weak_ptr(pdf_translations)](std::optional<std::string> extraction_id) {
          if (const auto active = worker.lock())
            active->extraction_changed(std::move(extraction_id));
        }
    );
    if (stop_requested_.load()) events_->stop();
  }
  // Observe changes before discovery starts so writes during the sweep are also queued.
  if (pdf_extractions) pdf_extractions->discover();
  if (pdf_translations) {
    // Startup verification and new installs can make earlier extractions eligible.
    translation_jobs_->packs()->on_installed([worker = std::weak_ptr(pdf_translations)] {
      if (const auto active = worker.lock()) active->extraction_changed(std::nullopt);
    });
    translation_jobs_->on_primary_language_changed([worker = std::weak_ptr(pdf_translations)] {
      if (const auto active = worker.lock()) active->extraction_changed(std::nullopt);
    });
    pdf_translations->extraction_changed(std::nullopt);
  }

  ingress_workers_.clear();
  save_workers_.clear();
  general_workers_.clear();
  sync_workers_.clear();
  model_workers_.clear();
  derived_workers_.clear();
  writer_workers_.clear();
  io_workers_.clear();

  // Core's derived work gives way to this listener's saves until it stops.
  holder::contract::register_user_work(std::make_shared<ListenerUserWork>(*this));

  std::mutex failure_mutex;
  std::exception_ptr worker_failure;
  std::atomic<bool> worker_failed{false};
  auto database_worker = [&](auto worker) {
    return [&, worker]() {
      try {
        (this->*worker)();
      } catch (...) {
        // A failed database open or worker initialization must reach the caller
        // after all threads have stopped, rather than terminate the process.
        std::lock_guard lock(failure_mutex);
        if (!worker_failure) worker_failure = std::current_exception();
        worker_failed.store(true);
      }
    };
  };

  ingress_workers_.reserve(concurrency_.ingress_workers);
  for (std::size_t i = 0; i < concurrency_.ingress_workers; ++i) {
    ingress_workers_.emplace_back([this]() {
      run_ingress_worker();
    });
  }

  save_workers_.reserve(concurrency_.save_workers);
  for (std::size_t i = 0; i < concurrency_.save_workers; ++i) {
    save_workers_.emplace_back(database_worker(&Listener::run_save_worker));
  }

  general_workers_.reserve(concurrency_.general_workers);
  for (std::size_t i = 0; i < concurrency_.general_workers; ++i) {
    general_workers_.emplace_back(database_worker(&Listener::run_general_worker));
  }

  for (std::size_t i = 0; i < concurrency_.sync_workers; ++i) {
    sync_workers_.emplace_back(database_worker(&Listener::run_sync_worker));
  }

  for (std::size_t i = 0; i < concurrency_.model_workers; ++i) {
    model_workers_.emplace_back(database_worker(&Listener::run_model_worker));
  }

  derived_workers_.reserve(concurrency_.derived_workers);
  for (std::size_t i = 0; i < concurrency_.derived_workers; ++i) {
    derived_workers_.emplace_back(database_worker(&Listener::run_derived_worker));
  }

  writer_workers_.reserve(concurrency_.writer_workers);
  for (std::size_t i = 0; i < concurrency_.writer_workers; ++i) {
    writer_workers_.emplace_back([this]() {
      run_writer_worker();
    });
  }

  start_accept_loop();
  io_workers_.reserve(concurrency_.io_threads);
  for (std::size_t i = 0; i < concurrency_.io_threads; ++i) {
    io_workers_.emplace_back([this]() {
      ioc_.run();
    });
  }

  while (!stop_requested_.load() && !signals.is_requested() && !worker_failed.load()) {
    std::this_thread::sleep_for(kPollDelay);
  }

  stop();
  if (nudge_wording_) nudge_wording_->request_stop();
  pdf_translations.reset();
  pdf_extractions.reset();

  for (auto& worker : ingress_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  for (auto& worker : save_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  for (auto& worker : general_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  for (auto* workers : {&sync_workers_, &model_workers_}) {
    for (auto& worker : *workers) {
      if (worker.joinable()) worker.join();
    }
  }
  for (auto& worker : derived_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  nudge_wording_.reset(); // once no worker is left to use it
  holder::contract::register_user_work(nullptr);
  for (auto& worker : writer_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }

  // Import jobs outlive the HTTP request that started them.
  holder::api::wait_for_asset_import_jobs();

  if (events_) events_->streams()->poll_workers().join();
  ioc_.stop();
  for (auto& worker : io_workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }

  ingress_workers_.clear();
  save_workers_.clear();
  general_workers_.clear();
  sync_workers_.clear();
  model_workers_.clear();
  derived_workers_.clear();
  writer_workers_.clear();
  io_workers_.clear();
  spdlog::info("listener shutdown requested");
  if (worker_failure) std::rethrow_exception(worker_failure);
}

void Listener::stop() {
  bool expected = false;
  if (!stop_requested_.compare_exchange_strong(expected, true)) {
    return;
  }

  if (translation_jobs_) translation_jobs_->request_stop();
  tag_assignments_.request_stop();
  if (provider_sessions_) provider_sessions_->stop_plan_requests();
  {
    std::lock_guard lock(event_service_mutex_);
    if (events_) events_->stop();
  }
  shutdown_queued_work();
  shutdown_active_sockets();
  ingress_queue_cv_.notify_all();
  lane_queue_cv_.notify_all();
  response_queue_cv_.notify_all();
  boost::system::error_code ec;
  ignore_result(acceptor_.close(ec)); // NOLINT(bugprone-unused-return-value)
}

std::size_t Listener::active_read_socket_count() const {
  std::lock_guard<std::mutex> lock(active_socket_mutex_);
  return active_read_sockets_.size();
}

std::size_t Listener::active_write_socket_count() const {
  std::lock_guard<std::mutex> lock(active_socket_mutex_);
  return active_write_sockets_.size();
}

std::size_t Listener::pending_socket_count() const {
  std::lock_guard<std::mutex> lock(ingress_queue_mutex_);
  return pending_sockets_.size();
}

std::size_t Listener::open_stream_count() {
  std::shared_ptr<holder::api::support::EventService> events;
  {
    std::lock_guard<std::mutex> lock(event_service_mutex_);
    events = events_;
  }
  const auto streams = events ? events->streams() : nullptr;
  return streams ? streams->open_count() : 0;
}

std::size_t Listener::save_queue_count() const {
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return save_queue_.size();
}

std::size_t Listener::response_queue_count() const {
  std::lock_guard<std::mutex> lock(response_queue_mutex_);
  return response_queue_.size();
}

std::size_t Listener::sync_queue_count() const {
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return sync_queue_.size();
}

std::size_t Listener::model_queue_count() const {
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return model_queue_.size();
}

std::size_t Listener::background_queue_count() const {
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return background_queue_.size();
}

std::size_t Listener::derived_queue_count() const {
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return derived_queue_.size();
}

bool Listener::user_work_waiting() const {
  // Both under the queue lock, which a save holds as it moves from queued to running.
  std::lock_guard<std::mutex> lock(lane_queue_mutex_);
  return saves_running_.load() > 0 || !save_queue_.empty();
}

std::size_t Listener::dropped_socket_count_for_test() const {
  return dropped_socket_count_for_test_.load();
}

void Listener::set_accepted_send_buffer_size_for_test(int bytes) {
  accepted_send_buffer_size_for_test_.store(bytes);
}

void Listener::enqueue_pending_socket_for_test() {
  std::lock_guard<std::mutex> lock(ingress_queue_mutex_);
  pending_sockets_.emplace_back(ioc_);
  ingress_queue_cv_.notify_one();
}

void Listener::start_accept_loop() {
  if (stop_requested_.load()) {
    return; // LCOV_EXCL_LINE
  }

  acceptor_.async_accept([this](boost::system::error_code ec, tcp::socket socket) mutable {
    if (!ec) holder::core::activity().connection_arrived();
    if (ec) {
      if (stop_requested_.load() || ec == boost::asio::error::operation_aborted ||
          ec == boost::asio::error::bad_descriptor) {
        return;
      }
      spdlog::error("accept failed: {}", ec.message()); // LCOV_EXCL_LINE
      if (!stop_requested_.load()) { // LCOV_EXCL_LINE
        start_accept_loop(); // LCOV_EXCL_LINE
      } // LCOV_EXCL_LINE
      return; // LCOV_EXCL_LINE
    }

    // LCOV_EXCL_START: stop-after-accept depends on shutdown timing.
    if (stop_requested_.load()) {
      boost::system::error_code close_ec;
      ignore_result(socket.shutdown(tcp::socket::shutdown_both, close_ec)
      ); // NOLINT(bugprone-unused-return-value)
      ignore_result(socket.close(close_ec)); // NOLINT(bugprone-unused-return-value)
      return;
    }
    // LCOV_EXCL_STOP

    if (const int send_buffer = accepted_send_buffer_size_for_test_.load(); send_buffer >= 0) {
      boost::system::error_code option_ec;
      ignore_result(
          socket.set_option(boost::asio::socket_base::send_buffer_size(send_buffer), option_ec)
      ); // NOLINT(bugprone-unused-return-value)
    }

    {
      std::lock_guard<std::mutex> lock(ingress_queue_mutex_);
      if (pending_sockets_.size() >= kMaxPendingAcceptedSockets) {
        spdlog::warn("accepted socket queue full; dropping socket");
        dropped_socket_count_for_test_.fetch_add(1);
        boost::system::error_code close_ec;
        ignore_result(socket.shutdown(tcp::socket::shutdown_both, close_ec)
        ); // NOLINT(bugprone-unused-return-value)
        ignore_result(socket.close(close_ec)); // NOLINT(bugprone-unused-return-value)
      } else {
        pending_sockets_.emplace_back(std::move(socket));
        ingress_queue_cv_.notify_one();
      }
    }

    if (!stop_requested_.load()) {
      start_accept_loop();
    }
  });
}

void Listener::run_ingress_worker() {
  while (true) {
    tcp::socket socket(ioc_);
    {
      std::unique_lock<std::mutex> lock(ingress_queue_mutex_);
      ingress_queue_cv_.wait(lock, [this]() {
        return stop_requested_.load() || !pending_sockets_.empty();
      });
      if (pending_sockets_.empty()) {
        if (stop_requested_.load()) {
          return;
        }
        continue; // LCOV_EXCL_LINE
      }
      socket = std::move(pending_sockets_.front());
      pending_sockets_.pop_front();
    }

    if (stop_requested_.load()) {
      close_socket(socket); // LCOV_EXCL_LINE
      continue; // LCOV_EXCL_LINE
    }

    auto prepared = Session::prepare_request(
        std::move(socket),
        [this](const Session::IoHandlePtr& active) { // LCOV_EXCL_LINE
          track_socket(active_socket_mutex_, active_read_sockets_, active);
        },
        [this](const Session::IoHandlePtr& active) { // LCOV_EXCL_LINE
          untrack_socket(active_socket_mutex_, active_read_sockets_, active);
        }
    );
    if (!prepared.has_value()) {
      continue;
    }
    if (stop_requested_.load()) {
      close_socket(prepared->socket); // LCOV_EXCL_LINE
      continue; // LCOV_EXCL_LINE
    }

    bool queued = false;
    {
      std::lock_guard<std::mutex> lock(lane_queue_mutex_);
      auto* target_queue = &foreground_queue_;
      if (prepared->lane == Session::RequestLane::Save) {
        target_queue = &save_queue_;
      } else if (prepared->lane == Session::RequestLane::Sync) {
        target_queue = &sync_queue_;
      } else if (prepared->lane == Session::RequestLane::Model) {
        target_queue = &model_queue_;
      } else if (prepared->lane == Session::RequestLane::Background) {
        target_queue = &background_queue_;
      } else if (prepared->lane == Session::RequestLane::Derived) {
        target_queue = &derived_queue_;
      }

      if (target_queue->size() < kMaxPreparedRequestsPerLane) {
        spdlog::debug( // LCOV_EXCL_LINE: compiled-out debug call retains a GCC line record.
            "queued request lane={} target={} queue_size_before={}",
            Session::lane_name(prepared->lane),
            std::string(prepared->req.target()),
            target_queue->size()
        );
        target_queue->emplace_back(std::move(*prepared));
        queued = true;
      }
    }

    if (!queued) {
      spdlog::warn( // LCOV_EXCL_LINE: spdlog macro expansion retains an unexecuted duplicate.
          "request lane queue full; rejecting lane={} target={}",
          Session::lane_name(prepared->lane),
          std::string(prepared->req.target())
      );
      reject_prepared_request(
          std::move(*prepared),
          http::status::service_unavailable,
          "server_busy",
          "Server busy. Please retry."
      );
      continue;
    }
    lane_queue_cv_.notify_all();
  }
}

std::unique_ptr<holder::git::GitOps> Listener::make_worker_git_ops() const {
  if (git_ops_ != nullptr || card_store_ == nullptr) return nullptr;
  auto git_ops = std::make_unique<holder::git::RealGitOps>();
  if (github_sharing_)
    git_ops->set_credential_provider(holder::github::sign_in_credentials(
        github_sharing_->sign_in,
        std::make_shared<holder::git::SshAgentAndFileCredentialProvider>()
    ));
  return git_ops;
}

std::deque<Session::PreparedRequest>::iterator Listener::next_in(
    std::deque<Session::PreparedRequest>& queue
) {
  return std::ranges::find_if(queue, [this](const auto& prepared) {
    return !turns_taken_.contains(turn_of(prepared));
  });
}

void Listener::run_save_worker() { run_lane_worker(save_queue_, Session::RequestLane::Save); }

void Listener::run_sync_worker() { run_lane_worker(sync_queue_, Session::RequestLane::Sync); }

void Listener::run_model_worker() { run_lane_worker(model_queue_, Session::RequestLane::Model); }

void Listener::run_derived_worker() {
  // Derived work is never waited on, so it runs below the threads that serve people.
  holder::platform::lower_current_thread_priority();
  run_lane_worker(derived_queue_, Session::RequestLane::Derived);
}

void Listener::run_lane_worker(
    std::deque<Session::PreparedRequest>& queue,
    Session::RequestLane lane
) {
  auto context = make_worker_context(
      db_,
      fts_,
      card_store_,
      runner_registry_,
      make_worker_git_ops(),
      shared_git_ops_,
      ai_runtime_executor_.get()
  );

  const bool saves = lane == Session::RequestLane::Save;
  // Saves in other projects write to the same database. Waiting out a very large one is better than
  // giving up on somebody's work.
  if (saves) sqlite3_busy_timeout(context.db.handle(), 60'000);

  while (true) {
    Session::PreparedRequest prepared{tcp::socket(ioc_), {}, {}, "", "", lane};
    std::string turn;
    {
      std::unique_lock<std::mutex> lock(lane_queue_mutex_);
      lane_queue_cv_.wait(lock, [this, &queue]() {
        return stop_requested_.load() || next_in(queue) != queue.end();
      });
      const auto chosen = next_in(queue);
      if (chosen == queue.end()) {
        if (stop_requested_.load()) {
          return;
        }
        continue; // LCOV_EXCL_LINE
      }
      prepared = std::move(*chosen);
      queue.erase(chosen);
      // Counted before the queue lock is released, so a save is never neither queued nor running.
      if (saves) saves_running_.fetch_add(1);
      turn = turn_of(prepared);
      if (!turn.empty()) turns_taken_.insert(turn);
    }

    const auto end_turn = [&] {
      if (saves) saves_running_.fetch_sub(1);
      if (turn.empty()) return;
      {
        std::lock_guard<std::mutex> lock(lane_queue_mutex_);
        turns_taken_.erase(turn);
      }
      lane_queue_cv_.notify_all();
    };
    if (should_drop_stale_background_request(prepared)) {
      drop_stale_request(prepared);
      end_turn();
      continue;
    }

    // Executing the request is work: keep the daemon from going idle until it is done.
    const auto activity_scope = holder::core::activity().begin();
    holder::core::activity().request_started(prepared.path);
    holder::core::shown_project().request_started(prepared.path);

    Session session(
        std::move(prepared),
        context.db,
        auth_token_,
        started_at_,
        context.card_store.get(),
        context.fts.get(),
        secret_store_,
        context.git_ops,
        context.runner_registry.get(),
        events_.get(),
        mcp_access_,
        translation_jobs_,
        provider_sessions_,
        github_sharing_,
        device_invitations_,
        script_python_,
        nudge_wording_.get(),
        &tag_assignments_
    );
    auto response = session.execute();
    end_turn();
    if (response.has_value()) {
      if (stop_requested_.load()) {
        close_socket(response->socket); // LCOV_EXCL_LINE
        continue; // LCOV_EXCL_LINE
      }
      {
        std::lock_guard<std::mutex> lock(response_queue_mutex_);
        response_queue_.emplace_back(std::move(*response));
      }
      response_queue_cv_.notify_one();
    }
  }
}

bool Listener::can_start_background_work() const {
  // At least one, or a listener with a single general worker would never do any.
  const auto free_for_foreground = concurrency_.general_workers > 1 ? 1U : 0U;
  const auto limit = std::max<std::size_t>(
      1,
      std::min(concurrency_.background_limit, concurrency_.general_workers - free_for_foreground)
  );
  return !background_queue_.empty() && background_running_ < limit;
}

void Listener::run_general_worker() {
  auto context = make_worker_context(
      db_,
      fts_,
      card_store_,
      runner_registry_,
      make_worker_git_ops(),
      shared_git_ops_,
      ai_runtime_executor_.get()
  );

  while (true) {
    Session::PreparedRequest
        prepared{tcp::socket(ioc_), {}, {}, "", "", Session::RequestLane::Foreground};
    {
      std::unique_lock<std::mutex> lock(lane_queue_mutex_);
      lane_queue_cv_.wait(lock, [this]() {
        return stop_requested_.load() || !foreground_queue_.empty() || can_start_background_work();
      });
      if (foreground_queue_.empty() && !can_start_background_work()) {
        if (stop_requested_.load()) {
          return;
        }
        continue; // LCOV_EXCL_LINE
      }

      if (!foreground_queue_.empty()) {
        prepared = std::move(foreground_queue_.front());
        foreground_queue_.pop_front();
      } else {
        prepared = std::move(background_queue_.front());
        background_queue_.pop_front();
        ++background_running_;
      }
    }

    // Counted under the queue's lock, so another worker sees the place as soon as it is free.
    const std::shared_ptr<void> background_place(nullptr, [this, lane = prepared.lane](void*) {
      if (lane != Session::RequestLane::Background) return;
      {
        std::lock_guard<std::mutex> lock(lane_queue_mutex_);
        --background_running_;
      }
      lane_queue_cv_.notify_all();
    });

    // Executing the request (including a streaming AI run) is work.
    const auto activity_scope = holder::core::activity().begin();
    holder::core::activity().request_started(prepared.path);
    holder::core::shown_project().request_started(prepared.path);

    if (should_drop_stale_background_request(prepared)) {
      drop_stale_request(prepared);
      continue;
    }

    Session session(
        std::move(prepared),
        context.db,
        auth_token_,
        started_at_,
        context.card_store.get(),
        context.fts.get(),
        secret_store_,
        context.git_ops,
        context.runner_registry.get(),
        events_.get(),
        mcp_access_,
        translation_jobs_,
        provider_sessions_,
        github_sharing_,
        device_invitations_,
        script_python_,
        nudge_wording_.get(),
        &tag_assignments_
    );
    auto response = session.execute();
    if (response.has_value()) {
      if (stop_requested_.load()) {
        close_socket(response->socket);
        continue; // LCOV_EXCL_LINE
      }
      {
        std::lock_guard<std::mutex> lock(response_queue_mutex_);
        response_queue_.emplace_back(std::move(*response));
      }
      response_queue_cv_.notify_one();
    }
  }
}

void Listener::run_writer_worker() {
  while (true) {
    Session::PreparedResponse prepared{tcp::socket(ioc_), {}, {}, {}};
    {
      std::unique_lock<std::mutex> lock(response_queue_mutex_);
      response_queue_cv_.wait(lock, [this]() {
        return stop_requested_.load() || !response_queue_.empty();
      });
      if (response_queue_.empty()) {
        if (stop_requested_.load()) {
          return;
        }
        continue; // LCOV_EXCL_LINE
      }
      prepared = std::move(response_queue_.front());
      response_queue_.pop_front();
    }
    const auto activity_scope = holder::core::activity().begin();
    Session::write_prepared_response(
        std::move(prepared),
        [this](const Session::IoHandlePtr& active) {
          track_socket(active_socket_mutex_, active_write_sockets_, active);
        },
        [this](const Session::IoHandlePtr& active) {
          untrack_socket(active_socket_mutex_, active_write_sockets_, active);
        }
    );
  }
}

void Listener::close_socket(tcp::socket& socket) {
  boost::system::error_code ec;
  ignore_result(socket.cancel(ec)); // NOLINT(bugprone-unused-return-value)
  ignore_result(socket.shutdown(tcp::socket::shutdown_both, ec)
  ); // NOLINT(bugprone-unused-return-value)
  ignore_result(socket.close(ec)); // NOLINT(bugprone-unused-return-value)
}

void Listener::shutdown_queued_work() {
  {
    std::lock_guard<std::mutex> lock(ingress_queue_mutex_);
    for (auto& socket : pending_sockets_) {
      close_socket(socket);
    }
    pending_sockets_.clear();
  }

  {
    std::lock_guard<std::mutex> lock(lane_queue_mutex_);
    for (auto& prepared : save_queue_) {
      close_socket(prepared.socket); // LCOV_EXCL_LINE
    }
    for (auto& prepared : foreground_queue_) {
      close_socket(prepared.socket); // LCOV_EXCL_LINE
    }
    for (auto* queue : {&sync_queue_, &model_queue_}) {
      for (auto& prepared : *queue) {
        close_socket(prepared.socket);
      }
      queue->clear();
    }
    for (auto& prepared : background_queue_) {
      close_socket(prepared.socket);
    }
    for (auto& prepared : derived_queue_) {
      close_socket(prepared.socket);
    }
    save_queue_.clear();
    foreground_queue_.clear();
    background_queue_.clear();
    derived_queue_.clear();
  }

  {
    std::lock_guard<std::mutex> lock(response_queue_mutex_);
    for (auto& prepared : response_queue_) {
      close_socket(prepared.socket);
    }
    response_queue_.clear();
  }
}

void Listener::shutdown_active_sockets() {
  std::vector<Session::IoHandlePtr> sockets_to_cancel;
  {
    std::lock_guard<std::mutex> lock(active_socket_mutex_);
    sockets_to_cancel.reserve(active_read_sockets_.size() + active_write_sockets_.size());
    sockets_to_cancel
        .insert(sockets_to_cancel.end(), active_read_sockets_.begin(), active_read_sockets_.end());
    sockets_to_cancel.insert(
        sockets_to_cancel.end(),
        active_write_sockets_.begin(),
        active_write_sockets_.end()
    );
  }

  for (const auto& io_handle : sockets_to_cancel) {
    if (io_handle != nullptr && io_handle->cancel) {
      io_handle->cancel();
    }
  }
}

} // namespace holder::api
