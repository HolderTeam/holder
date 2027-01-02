#pragma once

#include "ai/NudgeWording.h"
#include "api/AiTagAssignments.h"
#include "api/ConcurrencyProfile.h"
#include "api/Session.h"
#include "card/CardStore.h"
#include "core/SerialExecutor.h"
#include "git/ExecutorGitOps.h"
#include "git/GitOps.h"
#include "index/FtsIndexer.h"
#include "llm/RunnerRegistry.h"
#include "platform/Db.h"
#include "platform/Signal.h"
#include "privacy/SecretStore.h"

#include <boost/asio.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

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

namespace mcp {
struct Access;
}

class Listener {
 public:
  struct BoundInfo {
    std::string bind;
    unsigned short port = 0;
  };

  Listener(
      std::string bind,
      unsigned short port,
      holder::platform::Db& db,
      const std::string& auth_token,
      std::chrono::steady_clock::time_point started_at,
      holder::card::CardStore* card_store,
      holder::index::FtsIndexer* fts,
      holder::privacy::SecretStore* secret_store = nullptr,
      holder::git::GitOps* git_ops = nullptr,
      holder::llm::RunnerRegistry* runner_registry = nullptr,
      holder::api::ConcurrencyProfile concurrency = {},
      const mcp::Access* mcp_access = nullptr,
      TranslationPreviewJobs* translation_jobs = nullptr,
      auth::chadjeopardy::SessionManager* provider_sessions = nullptr,
      github::GitHubSharing* github_sharing = nullptr,
      home::DeviceInvitations* device_invitations = nullptr,
      scripts::PythonInstall* script_python = nullptr
  );

  BoundInfo start();
  void run(const holder::core::SignalHandler& signals);
  void stop();
  std::size_t active_read_socket_count() const;
  std::size_t active_write_socket_count() const;
  std::size_t pending_socket_count() const;
  // Open event streams (change feed and AI streams); 0 before the server has started.
  std::size_t open_stream_count();
  std::size_t save_queue_count() const;
  std::size_t response_queue_count() const;
  std::size_t sync_queue_count() const;
  std::size_t model_queue_count() const;
  std::size_t background_queue_count() const;
  std::size_t derived_queue_count() const;
  // Whether a save is queued or running, so derived work gives way.
  bool user_work_waiting() const;
  std::size_t dropped_socket_count_for_test() const;
  void enqueue_pending_socket_for_test();
  // Applies SO_SNDBUF to sockets accepted after this call, so a test can hold a response in
  // the writer. 0 is meaningful: on Windows only a zero send buffer keeps an overlapped send
  // pending until the peer reads; any other size lets the kernel complete it at once.
  void set_accepted_send_buffer_size_for_test(int bytes);

 private:
  using tcp = boost::asio::ip::tcp;

  boost::asio::io_context ioc_;
  tcp::acceptor acceptor_;
  std::string bind_;
  unsigned short port_;
  holder::platform::Db& db_;
  const std::string& auth_token_;
  std::chrono::steady_clock::time_point started_at_;
  holder::card::CardStore* card_store_ = nullptr;
  holder::index::FtsIndexer* fts_ = nullptr;
  holder::privacy::SecretStore* secret_store_ = nullptr;
  holder::git::GitOps* git_ops_ = nullptr;
  holder::llm::RunnerRegistry* runner_registry_ = nullptr;
  holder::api::ConcurrencyProfile concurrency_;
  const mcp::Access* mcp_access_;
  TranslationPreviewJobs* translation_jobs_;
  auth::chadjeopardy::SessionManager* provider_sessions_;
  github::GitHubSharing* github_sharing_;
  home::DeviceInvitations* device_invitations_;
  scripts::PythonInstall* script_python_;
  std::mutex event_service_mutex_;
  std::shared_ptr<holder::api::support::EventService> events_;
  // Only when the caller supplied git_ops_; otherwise each worker has its own.
  holder::git::GitOps* shared_git_ops_ = nullptr;
  std::unique_ptr<holder::core::SerialExecutor> git_executor_;
  std::unique_ptr<holder::git::ExecutorGitOps> executor_git_ops_;
  std::unique_ptr<holder::core::SerialExecutor> ai_runtime_executor_;
  std::unique_ptr<holder::ai::NudgeWording> nudge_wording_;
  TagAssignments tag_assignments_;

  mutable std::mutex ingress_queue_mutex_;
  std::condition_variable ingress_queue_cv_;
  std::deque<tcp::socket> pending_sockets_;
  mutable std::mutex lane_queue_mutex_;
  std::condition_variable lane_queue_cv_;
  std::deque<Session::PreparedRequest> save_queue_;
  std::deque<Session::PreparedRequest> foreground_queue_;
  std::deque<Session::PreparedRequest> sync_queue_;
  std::deque<Session::PreparedRequest> model_queue_;
  std::deque<Session::PreparedRequest> background_queue_;
  std::deque<Session::PreparedRequest> derived_queue_;
  std::set<std::string> turns_taken_; // Guarded by lane_queue_mutex_.
  std::size_t background_running_ = 0; // Guarded by lane_queue_mutex_.
  // Saves being served: with those queued, what derived work gives way to.
  std::atomic<std::size_t> saves_running_{0};
  mutable std::mutex response_queue_mutex_;
  std::condition_variable response_queue_cv_;
  std::deque<Session::PreparedResponse> response_queue_;
  mutable std::mutex active_socket_mutex_;
  std::unordered_set<Session::IoHandlePtr> active_read_sockets_;
  std::unordered_set<Session::IoHandlePtr> active_write_sockets_;
  std::atomic<bool> stop_requested_{false};
  std::atomic<std::size_t> dropped_socket_count_for_test_{0};
  std::atomic<int> accepted_send_buffer_size_for_test_{-1}; // negative: leave the OS default
  std::vector<std::thread> ingress_workers_;
  std::vector<std::thread> save_workers_;
  std::vector<std::thread> general_workers_;
  std::vector<std::thread> sync_workers_;
  std::vector<std::thread> model_workers_;
  std::vector<std::thread> derived_workers_;
  std::vector<std::thread> writer_workers_;
  std::vector<std::thread> io_workers_;

  void start_accept_loop();
  std::unique_ptr<holder::git::GitOps> make_worker_git_ops() const;
  void run_ingress_worker();
  void run_save_worker();
  // The first request that needn't wait for its turn. With lane_queue_mutex_ held.
  std::deque<Session::PreparedRequest>::iterator next_in(std::deque<Session::PreparedRequest>& queue
  );
  void run_sync_worker();
  void run_model_worker();
  void run_derived_worker();
  void run_lane_worker(std::deque<Session::PreparedRequest>& queue, Session::RequestLane lane);
  void run_general_worker();
  // With lane_queue_mutex_ held.
  bool can_start_background_work() const;
  void run_writer_worker();
  void close_socket(tcp::socket& socket);
  void shutdown_queued_work();
  void shutdown_active_sockets();
};

} // namespace holder::api
