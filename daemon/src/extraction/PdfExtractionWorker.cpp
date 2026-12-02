#include "extraction/PdfExtractionWorker.h"

#include "api/AssetContent.h"
#include "api/support/Time.h"
#include "core/ActivityTracker.h"
#include "extraction/PdfText.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "resource/AssetLookup.h"
#include "resource/ExtractionStore.h"

#include <spdlog/spdlog.h>

#include <chrono>
#include <unordered_map>
#include <utility>

namespace holder::extraction {
namespace {

using holder::resource::ResourceRepo;
using Clock = std::chrono::steady_clock;

} // namespace

std::optional<holder::contract::Extraction> prepare_pdf_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore& secrets,
    holder::git::GitOps& git,
    const ResourceRepo::AssetSource& source,
    const std::atomic<bool>& stop
) {
  const holder::privacy::ProjectKeyScope keys;
  const auto lookup = holder::resource::find_resource_asset(
      db,
      source.resource_id,
      source.asset_id,
      source.project_id
  );
  const auto* selected = std::get_if<holder::resource::SelectedAsset>(&lookup);
  if (!selected || selected->asset.plaintext_sha256 != source.plaintext_sha256 ||
      selected->asset.byte_size <= 0 || selected->asset.byte_size > max_pdf_bytes) {
    return std::nullopt;
  }

  const auto activity = holder::core::activity().begin();
  std::shared_ptr<const holder::api::RecoveredAsset> recovered;
  for (const auto& placement : selected->asset.placements) {
    if (stop.load()) return std::nullopt;
    try {
      recovered = holder::api::recover_asset_content(
          db,
          &secrets,
          &git,
          holder::identity::uuid_v4,
          source.resource_id,
          source.asset_id,
          placement.placement_id,
          source.project_id,
          max_pdf_bytes
      );
      break;
    } catch (const holder::privacy::PrivacyError&) {
      throw;
    } catch (const std::exception&) {
      // A synced placement may lack a local binding. Try the asset's other placements.
    }
  }
  if (!recovered || recovered->asset.plaintext_sha256 != source.plaintext_sha256)
    return std::nullopt;
  auto pages = extract_pdf_text(recovered->path, stop);
  if (pages.empty() || stop.load()) return std::nullopt;
  auto provenance = pdf_provenance();
  return holder::contract::Extraction{
      holder::resource::extraction_id(source, provenance.operation),
      source.project_id,
      {source.resource_id, source.asset_id, source.plaintext_sha256},
      std::move(provenance),
      std::move(pages),
      holder::api::support::now_epoch_seconds()
  };
}

PdfExtractionWorker::PdfExtractionWorker(
    std::filesystem::path database,
    holder::privacy::SecretStore& secrets
)
    : worker_([this, database = std::move(database), &secrets] {
        run(database, secrets);
      }) {}

PdfExtractionWorker::~PdfExtractionWorker() {
  {
    const std::lock_guard lock(mutex_);
    stop_.store(true);
  }
  wake_.notify_one();
  worker_.join();
}

void PdfExtractionWorker::run(
    const std::filesystem::path& database,
    holder::privacy::SecretStore& secrets
) {
  const auto provenance = pdf_provenance();
  holder::git::RealGitOps git;
  std::unordered_map<std::string, Clock::time_point> retry_after;
  while (!stop_.load()) {
    try {
      holder::platform::Db db;
      db.open(database, holder::platform::DbOpen::ExistingOnly);
      ResourceRepo repo(db);
      const auto now = Clock::now();
      std::erase_if(retry_after, [now](const auto& failed) {
        return failed.second <= now;
      });
      std::string cursor;
      while (!stop_.load()) {
        const auto batch = repo.list_pdf_sources(cursor, 64);
        if (batch.empty()) break;
        cursor = batch.back().asset_id;
        for (const auto& source : batch) {
          if (stop_.load()) break;
          const auto id = holder::resource::extraction_id(source, provenance.operation);
          if (retry_after.contains(id) ||
              !holder::resource::needs_extraction(repo, source, provenance.operation))
            continue;
          try {
            if (const auto result = prepare_pdf_extraction(db, secrets, git, source, stop_);
                result && !stop_.load()) {
              const holder::privacy::ProjectKeyScope keys;
              if (holder::resource::save_extraction(db, git, *result)) continue;
            }
          } catch (const std::exception& error) {
            spdlog::debug("PDF extraction failed for asset {}: {}", source.asset_id, error.what());
          }
          retry_after.emplace(id, Clock::now() + std::chrono::minutes(5));
        }
      }
    } catch (const std::exception& error) {
      spdlog::debug("Could not scan for PDF extractions: {}", error.what());
    }
    std::unique_lock lock(mutex_);
    wake_.wait_for(lock, std::chrono::seconds(10), [this] {
      return stop_.load();
    });
  }
}

} // namespace holder::extraction
