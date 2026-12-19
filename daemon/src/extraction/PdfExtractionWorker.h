#pragma once

#include "api/Contract.h"
#include "api/generated/DaemonTypes.h"
#include "resource/ResourceRepo.h"

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

namespace holder::privacy {
class SecretStore;
}
namespace holder::git {
class GitOps;
}
namespace holder::llm {
class RunnerClient;
}

namespace holder::extraction {

struct PreparedExtraction {
  holder::contract::Extraction extraction;
  std::optional<holder::contract::OcrProvenance> ocr;
  std::vector<int> deferred_ocr_pages;
  std::optional<holder::api::PlanningTrace> planning_trace;
};

enum class ExtractionMode { Background, Reviewed };

std::optional<PreparedExtraction> prepare_asset_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore& secrets,
    holder::git::GitOps& git,
    const holder::resource::ResourceRepo::AssetSource& source,
    const std::atomic<bool>& stop,
    ExtractionMode mode,
    std::optional<std::string_view> language = std::nullopt
);

// One worker discovers missing results from the local project projection. Its database
// connection is independent of the listener's card-save workers.
class PdfExtractionWorker {
 public:
  PdfExtractionWorker(
      std::filesystem::path database,
      holder::privacy::SecretStore& secrets,
      std::shared_ptr<holder::llm::RunnerClient> title_runner = {}
  );
  ~PdfExtractionWorker();
  PdfExtractionWorker(const PdfExtractionWorker&) = delete;
  PdfExtractionWorker& operator=(const PdfExtractionWorker&) = delete;

  // Request a full pass at startup or after change-feed recovery.
  void discover();
  void resource_changed(std::string resource_id);

 private:
  void run(const std::filesystem::path& database, holder::privacy::SecretStore& secrets);
  void queue_title(const holder::resource::ResourceRepo::AssetSource& source);
  void run_titles(
      const std::filesystem::path& database,
      holder::privacy::SecretStore& secrets,
      holder::llm::RunnerClient* runner
  );
  void stop_workers();
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable title_wake_;
  bool discover_{false};
  std::set<std::string> pending_;
  std::unordered_map<std::string, holder::resource::ResourceRepo::AssetSource> pending_titles_;
  std::thread worker_;
  std::thread title_worker_;
};

} // namespace holder::extraction
