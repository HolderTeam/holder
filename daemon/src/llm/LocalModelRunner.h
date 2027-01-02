#pragma once

#include "llm/RunnerTypes.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace holder::llm {

class OwnedProcess;

class LocalModelRunner {
 public:
  using StreamGenerateOverride = std::function<
      bool(const std::string&, const std::string&, const std::string&, const std::function<void(const std::string&)>&, std::string*)>;

  LocalModelRunner();
  LocalModelRunner(std::string host, std::string port, std::string exec_path, bool allow_spawn);
  ~LocalModelRunner();

  void start_background_probe();
  RunnerStatus status() const;
  RunnerStatus retry();
  void stop();

  using PullProgress = RunnerPullProgress;
  using PullJob = RunnerPullJob;

  PullJob start_pull(const std::string& model);
  std::optional<PullJob> get_pull(const std::string& job_id) const;
  std::vector<PullJob> list_pulls() const;
  std::optional<LocalModel> find_model(const std::string& name);
  std::optional<std::string> generate_local_suggestion(
      const std::string& prompt,
      const std::atomic<bool>& stop,
      std::optional<std::string_view> preferred_model = std::nullopt,
      std::chrono::milliseconds timeout = std::chrono::seconds(5),
      const SuggestionOptions& suggestion = {}
  );
  bool stream_generate(
      const std::string& model,
      const std::string& prompt,
      const std::string& options_json,
      const std::function<void(const std::string&)>& on_chunk,
      std::string* error,
      ChatTurn* chat = nullptr
  );
  void set_fake_mode(bool enabled);
  void set_status_override_for_tests(const std::optional<RunnerStatus>& status);
  void set_stream_generate_override_for_tests(StreamGenerateOverride override_fn);
  void clear_overrides_for_tests();
  void set_usual_folders_for_tests(std::vector<std::filesystem::path> folders);

 private:
  void probe(bool allow_spawn);
  bool http_json(
      const std::string& target,
      std::string* out,
      std::string* error,
      const std::string& post = {}
  );
  std::size_t local_tool_context(const std::string& model);
  std::filesystem::path find_program() const;
  bool try_spawn(std::string* error);
  void run_pull(const std::string& job_id, const std::string& model);
  void maybe_complete_fake_pulls_locked() const;
  static std::string generate_job_id();

  std::string host_;
  std::string port_;
  std::string exec_path_;
  bool allow_spawn_ = true;
  // Where Ollama is looked for when it isn't in PATH.
#ifdef __APPLE__
  // An app opened from the Dock or Finder has none of these in its PATH.
  std::vector<std::filesystem::path> usual_folders_{
      "/usr/local/bin",
      "/opt/homebrew/bin",
      "/Applications/Ollama.app/Contents/Resources",
  };
#else
  std::vector<std::filesystem::path> usual_folders_;
#endif

  std::atomic<bool> spawn_attempted_{false};
  std::atomic<bool> background_started_{false};
  std::atomic<bool> closing_{false}; // gives up a probe that is waiting for its server
  bool fake_mode_ = false;

  mutable std::mutex mu_;
  RunnerStatus status_;
  std::string last_chat_model_;
  std::optional<RunnerStatus> status_override_for_tests_;
  StreamGenerateOverride stream_generate_override_for_tests_;
  std::thread background_thread_;
  std::mutex pull_threads_mu_;
  std::vector<std::thread> pull_threads_;
  std::mutex process_mu_;
  bool stopped_ = false;
  std::unique_ptr<OwnedProcess> process_;

  mutable std::mutex pulls_mu_;
  mutable std::unordered_map<std::string, PullJob> pulls_;
};

} // namespace holder::llm
