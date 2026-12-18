#include "api/ExtractionPreview.h"

#include "api/generated/DaemonTypes.h"
#include "api/support/Time.h"
#include "extraction/PdfExtractionWorker.h"
#include "extraction/PdfText.h"
#include "llm/RunnerRegistry.h"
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
  std::optional<holder::contract::OcrProvenance> ocr;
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
    holder::llm::RunnerRegistry* registry,
    std::string project_id,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> extraction_id,
    std::optional<std::string> ocr_language
) {
  if (!secret_store || !git_ops) throw ExtractionUnavailable("PDF extraction is unavailable.");
  const std::unique_lock processing(preview_worker, std::try_to_lock);
  if (!processing) throw ExtractionConflict("Another PDF preview is being prepared.");
  const auto lookup = holder::resource::find_resource_asset(db, resource_id, asset_id, project_id);
  const auto* selected = std::get_if<holder::resource::SelectedAsset>(&lookup);
  if (!selected) throw ExtractionNotFound("Source asset not found in this project.");
  if (!holder::resource::is_extractable(selected->asset.media_type))
    throw ExtractionUnprocessable("The source asset must be a PDF, PNG or JPEG.");
  const holder::resource::ResourceRepo::AssetSource source{
      project_id,
      resource_id,
      asset_id,
      selected->asset.plaintext_sha256,
      selected->asset.media_type
  };
  std::optional<std::string> base;
  if (extraction_id) {
    base = holder::resource::extraction_revision(
        db,
        source,
        source.media_type == "application/pdf" ? holder::extraction::pdf_extraction_operation
                                               : holder::resource::image_ocr_operation,
        *extraction_id
    );
    if (!base) throw ExtractionNotFound("Saved extraction not found for this asset.");
  }

  const std::atomic<bool> stop{false};
  std::optional<holder::extraction::PreparedExtraction> result;
  try {
    result = holder::extraction::prepare_asset_extraction(
        db,
        *secret_store,
        *git_ops,
        source,
        stop,
        holder::extraction::ExtractionMode::Reviewed,
        ocr_language,
        registry ? registry->get_client(holder::llm::RunnerRegistry::kAutoLocalRunnerId) : nullptr
    );
  } catch (const holder::privacy::PrivacyError&) {
    throw ExtractionUnavailable("The project key could not be used.");
  } catch (const holder::extraction::OcrLanguageUnavailable& error) {
    throw ExtractionUnprocessable(error.what());
  } catch (const std::runtime_error&) {
    throw ExtractionUnprocessable("The source asset could not be processed.");
  }
  if (!result)
    throw ExtractionUnprocessable(
        "No text could be extracted from an accessible copy of this asset."
    );
  std::size_t byte_count = 0;
  for (const auto& page : result->extraction.pages) {
    byte_count += page.text.size();
    if (byte_count > 16U * 1024 * 1024)
      throw ExtractionUnprocessable("The extracted text is too large for a preview.");
  }
  if (extraction_id) result->extraction.extraction_id = *extraction_id;
  ExtractionPreview preview{
      uuid_v4(),
      std::move(result->extraction),
      std::move(base),
      std::move(result->planning_trace)
  };
  const std::lock_guard lock(preview_mutex);
  prune_previews();
  if (previews.size() >= 8)
    throw ExtractionUnavailable("Too many PDF previews are awaiting a decision.");
  previews.emplace(
      preview.preview_id,
      std::make_shared<PendingPreview>(
          PendingPreview{preview, std::move(result->ocr), Clock::now() + std::chrono::minutes(10)}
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
        preview_id,
        entry->ocr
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

ExtractionPreviewDiscard discard_pdf_extraction_preview(
    std::string project_id,
    std::string preview_id
) {
  const std::lock_guard lock(preview_mutex);
  prune_previews();
  const auto it = previews.find(preview_id);
  if (it == previews.end() || it->second->preview.result.project_id != project_id ||
      it->second->applying)
    return {false};
  previews.erase(it);
  return {true};
}

} // namespace holder::api
