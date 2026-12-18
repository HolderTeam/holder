#include "extraction/PdfExtractionWorker.h"

#include "extraction/OcrLanguageSelection.h"

#include "api/AssetContent.h"
#include "api/support/Time.h"
#include "core/ActivityTracker.h"
#include "extraction/PdfText.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "llm/RunnerClient.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "resource/AssetLookup.h"
#include "resource/DocumentTitle.h"
#include "resource/ExtractionStore.h"
#include "translation/LanguageDetection.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <utility>

namespace holder::extraction {
namespace {

using holder::resource::ResourceRepo;
using Clock = std::chrono::steady_clock;

std::optional<std::string> generate_document_title(
    holder::llm::RunnerClient& runner,
    const std::string& model_name,
    const std::string& source
) {
  try {
    auto end = std::min(std::size_t{2000}, source.size());
    while (end < source.size() && (static_cast<unsigned char>(source[end]) & 0xc0) == 0x80)
      --end;
    const std::string prompt =
        "Give this PDF a concise descriptive title in its original language. "
        "Return only the title on one line.\n\n" +
        source.substr(0, end);
    std::string title;
    if (!runner.stream_generate(
            model_name,
            prompt,
            R"({"num_predict":80})",
            [&](const std::string& chunk) {
              if (title.size() <= 400) title.append(chunk, 0, 401 - title.size());
            },
            nullptr
        ))
      return std::nullopt;
    return title;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::string available_title_model(const holder::llm::RunnerClient& runner) {
  try {
    const auto status = runner.status();
    if (!status.available || status.models.empty()) return {};
    return std::ranges::min_element(status.models, {}, &holder::llm::LocalModel::size)->name;
  } catch (const std::exception&) {
    return {};
  }
}

} // namespace

std::optional<PreparedExtraction> prepare_asset_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore& secrets,
    holder::git::GitOps& git,
    const ResourceRepo::AssetSource& source,
    const std::atomic<bool>& stop,
    ExtractionMode mode,
    std::optional<std::string_view> language,
    holder::llm::RunnerClient* title_runner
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
      selected->asset.media_type != source.media_type ||
      !holder::resource::is_extractable(source.media_type) || selected->asset.byte_size <= 0 ||
      selected->asset.byte_size > max_extraction_bytes) {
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
          max_extraction_bytes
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
  const bool pdf = source.media_type == "application/pdf";
  std::optional<holder::api::PlanningTrace> trace;
  auto text = [&] {
    if (language == "auto")
      return extract_with_automatic_ocr(recovered->path, pdf, stop, trace.emplace());
    if (pdf && mode == ExtractionMode::Background && !language && !configured_ocr_language() &&
        holder::translation::source_language_detection_enabled()) {
      holder::api::PlanningTrace background_trace;
      try {
        return extract_with_automatic_ocr(
            recovered->path,
            pdf,
            stop,
            background_trace,
            AutomaticOcrFallback::UseDefault
        );
      } catch (const OcrLanguageUnavailable&) {
        // A recognizer that was available during planning may fail to load.
      }
    }
    return pdf ? extract_pdf_text(recovered->path, stop, language)
               : extract_image_text(recovered->path, stop, language);
  }();
  if (text.pages.empty() || stop.load()) return std::nullopt;
  std::optional<holder::contract::DocumentTitle> title;
  if (pdf) {
    const auto& filename = selected->asset.original_filename;
    const auto owner = ResourceRepo(db).get_bundle(source.resource_id);
    const auto user_title = owner && owner->assets.size() == 1 && owner->resource.label != filename
                                ? std::string_view(owner->resource.label)
                                : std::string_view{};
    const holder::resource::DocumentTitleEvidence evidence{
        text.metadata_title,
        filename,
        text.layout_title,
        user_title
    };
    const auto first_text = std::ranges::find_if(text.pages, [](const auto& page) {
      return page.text.find_first_not_of(" \t\r\n\f\v") != std::string::npos;
    });
    if (title_runner && first_text != text.pages.end()) {
      std::string model_name;
      title = holder::resource::resolve_document_title(
          evidence,
          stop,
          [&] {
            return generate_document_title(*title_runner, model_name, first_text->text);
          },
          [&] {
            model_name = available_title_model(*title_runner);
            return !model_name.empty();
          }
      );
    } else {
      title = holder::resource::resolve_document_title(evidence, stop);
    }
  }
  if (stop.load()) return std::nullopt;
  return PreparedExtraction{
      {holder::resource::extraction_id(source, text.provenance.operation),
       source.project_id,
       {source.resource_id, source.asset_id, source.plaintext_sha256},
       std::move(text.provenance),
       std::move(text.pages),
       holder::api::support::now_epoch_seconds(),
       std::move(title)},
      std::move(text.ocr),
      std::move(text.deferred_ocr_pages),
      std::move(trace)
  };
}

PdfExtractionWorker::PdfExtractionWorker(
    std::filesystem::path database,
    holder::privacy::SecretStore& secrets,
    std::shared_ptr<holder::llm::RunnerClient> title_runner
)
    : worker_(
          [this, database = std::move(database), &secrets, title_runner = std::move(title_runner)] {
            run(database, secrets, title_runner.get());
          }
      ) {}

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
    holder::privacy::SecretStore& secrets,
    holder::llm::RunnerClient* title_runner
) {
  holder::git::RealGitOps git;
  constexpr auto retry_delay = std::chrono::minutes(5);
  std::unordered_map<std::string, Clock::time_point> retry_after;
  auto discover_after = Clock::time_point::max();
  while (!stop_.load()) {
    auto next = discover_after;
    for (const auto& [resource_id, due] : retry_after)
      next = std::min(next, due);
    std::unique_lock lock(mutex_);
    const auto ready = [this] {
      return stop_.load() || discover_ || !pending_.empty();
    };
    if (next == Clock::time_point::max()) {
      wake_.wait(lock, ready);
    } else {
      wake_.wait_until(lock, next, ready);
    }
    if (stop_.load()) return;
    auto resources = std::exchange(pending_, {});
    const auto now = Clock::now();
    const bool discover = std::exchange(discover_, false) || discover_after <= now;
    lock.unlock();
    if (discover) discover_after = Clock::time_point::max();
    std::erase_if(retry_after, [&](const auto& entry) {
      if (entry.second > now) return false;
      resources.insert(entry.first);
      return true;
    });

    try {
      holder::platform::Db db;
      db.open(database, holder::platform::DbOpen::ExistingOnly);
      ResourceRepo repo(db);
      const auto extract = [&](const ResourceRepo::AssetSource& source) {
        if (stop_.load()) return;
        try {
          const auto operation = source.media_type == "application/pdf"
                                     ? pdf_extraction_operation
                                     : holder::resource::image_ocr_operation;
          const auto deferred = holder::resource::deferred_ocr_revision(db, source, operation);
          if (!deferred && !holder::resource::needs_extraction(repo, source, operation)) return;
          const auto result = prepare_asset_extraction(
              db,
              secrets,
              git,
              source,
              stop_,
              ExtractionMode::Background,
              std::nullopt,
              title_runner
          );
          if (result && !stop_.load()) {
            const holder::privacy::ProjectKeyScope keys;
            if (deferred) {
              if (result->deferred_ocr_pages.empty() && holder::resource::complete_deferred_ocr(
                                                            db,
                                                            git,
                                                            result->extraction,
                                                            *deferred,
                                                            result->ocr
                                                        ))
                return;
            } else if (holder::resource::save_extraction(
                           db,
                           git,
                           result->extraction,
                           result->ocr,
                           result->deferred_ocr_pages
                       ) &&
                       result->deferred_ocr_pages.empty()) {
              return;
            }
          }
        } catch (const std::exception& error) {
          spdlog::debug("Text extraction failed for asset {}: {}", source.asset_id, error.what());
        }
        retry_after.try_emplace(source.resource_id, Clock::now() + retry_delay);
      };

      if (discover) {
        retry_after.clear();
        std::string cursor;
        while (!stop_.load()) {
          const auto batch = repo.list_extraction_sources(cursor, 64);
          if (batch.empty()) break;
          cursor = batch.back().asset_id;
          for (const auto& source : batch)
            extract(source);
        }
      } else {
        for (const auto& id : resources) {
          if (stop_.load()) break;
          retry_after.erase(id);
          const auto bundle = repo.get_bundle(id);
          if (!bundle) continue;
          for (const auto& asset : bundle->assets) {
            if (holder::resource::is_extractable(asset.media_type))
              extract(
                  {bundle->resource.project_id,
                   asset.resource_id,
                   asset.asset_id,
                   asset.plaintext_sha256,
                   asset.media_type}
              );
          }
        }
      }
    } catch (const std::exception& error) {
      spdlog::debug("Could not look up assets for extraction: {}", error.what());
      if (discover) discover_after = Clock::now() + retry_delay;
      for (const auto& id : resources)
        retry_after.try_emplace(id, Clock::now() + retry_delay);
    }
  }
}

void PdfExtractionWorker::discover() {
  {
    const std::lock_guard lock(mutex_);
    discover_ = true;
  }
  wake_.notify_one();
}

void PdfExtractionWorker::resource_changed(std::string resource_id) {
  {
    const std::lock_guard lock(mutex_);
    pending_.insert(std::move(resource_id));
  }
  wake_.notify_one();
}

} // namespace holder::extraction
