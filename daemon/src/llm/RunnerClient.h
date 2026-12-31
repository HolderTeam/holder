#pragma once

#include "llm/RunnerTypes.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::llm {

class RunnerClient {
 public:
  static constexpr std::chrono::milliseconds kSuggestionTimeout = std::chrono::seconds(5);

  virtual ~RunnerClient() = default; // LCOV_EXCL_LINE

  virtual void start_background_probe() = 0;
  virtual RunnerStatus status() const = 0;
  virtual RunnerStatus retry() = 0;
  virtual RunnerPullJob start_pull(const std::string& model) = 0;
  virtual std::optional<RunnerPullJob> get_pull(const std::string& job_id) const = 0;
  virtual std::vector<RunnerPullJob> list_pulls() const = 0;
  // Asks which model has this name now, without waiting behind a chat. No name means the first
  // model that can write.
  virtual std::optional<LocalModel> find_model(const std::string&) { return std::nullopt; }
  // Automatic suggestions must stay on the device, skip the chat queue and respect the deadline.
  // The format is a JSON schema that the answer has to follow. Without one, any text will do.
  virtual std::optional<std::string> generate_local_suggestion(
      const std::string&,
      const std::atomic<bool>&,
      std::optional<std::string_view> = std::nullopt,
      std::chrono::milliseconds = kSuggestionTimeout,
      const SuggestionOptions& = {}
  ) {
    return std::nullopt;
  }
  virtual bool stream_generate(
      const std::string& model,
      const std::string& prompt,
      const std::string& options_json,
      const std::function<void(const std::string&)>& on_chunk,
      std::string* error,
      ChatTurn* chat = nullptr
  ) = 0;
};

} // namespace holder::llm
