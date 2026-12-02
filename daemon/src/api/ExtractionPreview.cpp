#include "api/ExtractionPreview.h"

#include "api/generated/DaemonTypes.h"
#include "api/support/Time.h"
#include "extraction/PdfExtractionWorker.h"
#include "extraction/PdfText.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "resource/AssetLookup.h"
#include "resource/ExtractionStore.h"

#include <chrono>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace holder::api {
namespace {

using Clock = std::chrono::steady_clock;
using holder::resource::ExtractionSaveMode;

struct PendingPreview {
  ExtractionPreview preview;
  Clock::time_point expires;
  bool applying = false;
};

std::mutex preview_worker;
std::mutex preview_mutex;
std::unordered_map<std::string, std::shared_ptr<PendingPreview>> previews;

void prune_previews() {
  const auto now = Clock::now();
  std::erase_if(previews, [now](const auto& entry) {
    return !entry.second->applying && entry.second->expires <= now;
  });
}

ExtractionSaveMode mode_for(const std::string& mode, bool has_target) {
  if (mode == "alternative") return ExtractionSaveMode::Alternative;
  if (mode == "replace" && has_target) return ExtractionSaveMode::Replace;
  if (mode == "create" && !has_target) return ExtractionSaveMode::Create;
  throw ExtractionUnprocessable("The decision does not match the reviewed preview.");
}

} // namespace

ExtractionPreview preview_pdf_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    std::string project_id,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> extraction_id
) {
  if (!secret_store || !git_ops) throw ExtractionUnavailable("PDF extraction is unavailable.");
  const std::unique_lock processing(preview_worker, std::try_to_lock);
  if (!processing) throw ExtractionConflict("Another PDF preview is being prepared.");
  const auto lookup = holder::resource::find_resource_asset(db, resource_id, asset_id, project_id);
  const auto* selected = std::get_if<holder::resource::SelectedAsset>(&lookup);
  if (!selected) throw ExtractionNotFound("Source asset not found in this project.");
  if (selected->asset.media_type != "application/pdf")
    throw ExtractionUnprocessable("The source asset is not a PDF.");
  const holder::resource::ResourceRepo::AssetSource source{
      project_id,
      resource_id,
      asset_id,
      selected->asset.plaintext_sha256
  };
  std::optional<std::string> base;
  if (extraction_id) {
    base = holder::resource::extraction_revision(
        db,
        source,
        holder::extraction::pdf_provenance().operation,
        *extraction_id
    );
    if (!base) throw ExtractionNotFound("Saved extraction not found for this PDF.");
  }

  const std::atomic<bool> stop{false};
  std::optional<holder::contract::Extraction> result;
  try {
    result = holder::extraction::prepare_pdf_extraction(db, *secret_store, *git_ops, source, stop);
  } catch (const holder::privacy::PrivacyError&) {
    throw ExtractionUnavailable("The project key could not be used.");
  } catch (const std::runtime_error&) {
    throw ExtractionUnprocessable("The PDF could not be processed.");
  }
  if (!result)
    throw ExtractionUnprocessable("The PDF has no accessible supported copy on this device.");
  std::size_t byte_count = 0;
  for (const auto& page : result->pages) {
    byte_count += page.text.size();
    if (byte_count > 16U * 1024 * 1024)
      throw ExtractionUnprocessable("The extracted text is too large for a preview.");
  }
  if (extraction_id) result->extraction_id = *extraction_id;
  ExtractionPreview preview{uuid_v4(), std::move(*result), std::move(base)};
  const std::lock_guard lock(preview_mutex);
  prune_previews();
  if (previews.size() >= 8)
    throw ExtractionUnavailable("Too many PDF previews are awaiting a decision.");
  previews.emplace(
      preview.preview_id,
      std::make_shared<PendingPreview>(
          PendingPreview{preview, Clock::now() + std::chrono::minutes(10)}
      )
  );
  return preview;
}

holder::contract::Extraction save_pdf_extraction_preview(
    holder::platform::Db& db,
    holder::git::GitOps* git_ops,
    std::string project_id,
    std::string preview_id,
    ExtractionDecision decision
) {
  if (!git_ops) throw ExtractionUnavailable("PDF extraction is unavailable.");
  std::shared_ptr<PendingPreview> entry;
  ExtractionSaveMode mode;
  {
    const std::lock_guard lock(preview_mutex);
    prune_previews();
    const auto it = previews.find(preview_id);
    if (it == previews.end() || it->second->preview.result.project_id != project_id)
      throw ExtractionNotFound("Extraction preview not found.");
    entry = it->second;
    if (entry->applying) throw ExtractionConflict("Another request is saving this preview.");
    mode = mode_for(decision.mode, entry->preview.base_revision.has_value());
    entry->applying = true;
  }

  const auto save = [&]() {
    const holder::privacy::ProjectKeyScope keys;
    auto result = entry->preview.result;
    result.created_at = support::now_epoch_seconds();
    return holder::resource::save_reviewed_extraction(
        db,
        *git_ops,
        std::move(result),
        mode,
        entry->preview.base_revision,
        preview_id
    );
  };
  try {
    auto saved = save();
    if (!saved) throw ExtractionConflict("The source or saved extraction changed after review.");
    const std::lock_guard lock(preview_mutex);
    previews.erase(preview_id);
    return std::move(*saved);
  } catch (...) {
    const std::lock_guard lock(preview_mutex);
    entry->applying = false;
    try {
      throw;
    } catch (const holder::privacy::PrivacyError&) {
      throw ExtractionUnavailable("The project key could not be used.");
    }
  }
}

} // namespace holder::api
