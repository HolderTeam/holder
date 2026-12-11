#pragma once

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>

namespace holder::api {
class TranslationPreviewJobs;
}

namespace holder::translation {

class BackgroundPdfTranslation {
 public:
  BackgroundPdfTranslation(std::filesystem::path database, api::TranslationPreviewJobs& jobs);
  ~BackgroundPdfTranslation();
  void extraction_changed(std::optional<std::string> extraction_id);

 private:
  void run(const std::filesystem::path& database, api::TranslationPreviewJobs& jobs);

  std::mutex mutex_;
  std::condition_variable wake_;
  std::set<std::string> pending_;
  bool discover_ = false;
  std::atomic<bool> stop_{false};
  std::thread thread_;
};

} // namespace holder::translation
