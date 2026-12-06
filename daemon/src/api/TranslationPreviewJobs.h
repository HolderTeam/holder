#pragma once

#include "api/generated/DaemonTypes.h"
#include "core/SerialExecutor.h"
#include "translation/TranslationPreview.h"

#include <chrono>
#include <mutex>
#include <unordered_map>

namespace holder::api {

// Owns the in-memory previews and runs the configured engine on a dedicated worker.
class TranslationPreviewJobs {
 public:
  explicit TranslationPreviewJobs(holder::translation::TranslateSegments engine);
  ~TranslationPreviewJobs();
  void request_stop();
  void stop();
  TranslationPreviewJob enqueue(
      std::string project_id,
      holder::translation::PinnedTranslationSource source
  );
  TranslationPreviewJob get(const std::string& project_id, const std::string& job_id);

 private:
  using Clock = std::chrono::steady_clock;

  struct Job {
    std::string project_id;
    TranslationPreviewJob state;
    std::optional<Clock::time_point> expires;
  };

  void prune();
  void run(const std::string& id, holder::translation::PinnedTranslationSource source);

  holder::translation::TranslateSegments engine_;
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  std::unordered_map<std::string, Job> jobs_;
  // Join active work before destroying the engine and job states.
  holder::core::SerialExecutor worker_{"translation-previews"};
};

} // namespace holder::api
