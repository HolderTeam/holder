#pragma once

#include "api/generated/DaemonTypes.h"
#include "core/SerialExecutor.h"
#include "translation/TranslationPreview.h"

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace holder::api {

class TranslationPackService {
 public:
  virtual ~TranslationPackService() = default;
  virtual TranslationPackCatalog catalog() const = 0;
  virtual TranslationPack install(const std::string& id) = 0;
  virtual void on_installed(std::function<void()> notify) = 0;
  virtual void request_stop() = 0;
  virtual void stop() = 0;
};

// Owns the in-memory previews and runs the configured engine on a dedicated worker.
class TranslationPreviewJobs {
 public:
  explicit TranslationPreviewJobs(
      holder::translation::TranslateSegments engine,
      std::unique_ptr<TranslationPackService> packs = {},
      bool manual_model = false,
      bool (*gpu_available)() = nullptr,
      holder::translation::TranslateSegments reviewed_engine = {}
  );
  ~TranslationPreviewJobs();
  void request_stop();
  void stop();
  void require_ready(const TranslationPreviewRequest& request) const;
  std::optional<holder::contract::NewTranslation> translate_in_background(
      holder::translation::PinnedTranslationSource source
  );
  std::optional<std::string> translate_title_in_background(std::string title, std::string target);
  AutomaticPdfTranslationNeeds translation_needs(
      const holder::translation::PinnedTranslationSource& source
  ) const;
  void on_primary_language_changed(std::function<void()> notify);
  void primary_language_changed();
  bool gpu_available() const { return gpu_available_ && gpu_available_(); }
  TranslationPackService* packs() const { return packs_.get(); }
  bool automatic_translation_enabled() const { return packs_ && !manual_model_; }
  TranslationPreviewJob enqueue(
      std::string project_id,
      holder::translation::PinnedTranslationSource source
  );
  TranslationPreviewJob get(const std::string& project_id, const std::string& job_id);
  bool discard(const std::string& project_id, const std::string& job_id);

 private:
  using Clock = std::chrono::steady_clock;

  struct Job {
    std::string project_id;
    TranslationPreviewJob state;
    std::optional<Clock::time_point> expires;
    holder::translation::PinnedTranslationSource source;
    std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
  };

  void prune();
  void run(const std::string& id);

  holder::translation::TranslateSegments engine_;
  holder::translation::TranslateSegments reviewed_engine_;
  std::unique_ptr<TranslationPackService> packs_;
  bool manual_model_;
  bool (*gpu_available_)();
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  std::function<void()> primary_language_changed_;
  std::unordered_map<std::string, Job> jobs_;
  // Join active work before destroying the engine and job states.
  holder::core::SerialExecutor worker_{"translation-previews"};
};

} // namespace holder::api
