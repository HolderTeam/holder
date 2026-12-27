#include "extraction/PdfExtractionWorker.h"

#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiRunnerRepo.h"
#include "extraction/OcrLanguageSelection.h"

#include "api/AssetContent.h"
#include "api/support/Time.h"
#include "core/ActivityTracker.h"
#include "extraction/PdfText.h"
#include "git/GitOps.h"
#include "identity/Uuid.h"
#include "llm/RunnerClient.h"
#include "llm/RunnerModelRef.h"
#include "llm/RunnerRegistry.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectKeyScope.h"
#include "resource/AssetLookup.h"
#include "resource/DocumentTitle.h"
#include "resource/ExtractionStore.h"
#include "translation/LanguageDetection.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <unordered_map>
#include <utility>

namespace holder::extraction {
namespace {

using holder::resource::ResourceRepo;
using Clock = std::chrono::steady_clock;

void log_extraction_stage(const ResourceRepo::AssetSource& source, std::string_view stage) {
  if (std::getenv("HOLDER_TEST_OCR_TIMINGS"))
    spdlog::info("Text extraction for asset {}: {}", source.asset_id, stage);
}

std::shared_ptr<const holder::api::RecoveredAsset> recover_extraction_asset(
    holder::platform::Db& db,
    holder::privacy::SecretStore& secrets,
    holder::git::GitOps& git,
    const ResourceRepo::AssetSource& source,
    const std::atomic<bool>& stop
) {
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
    return {};
  }

  std::shared_ptr<const holder::api::RecoveredAsset> recovered;
  std::string reason = "it has no placements";
  for (const auto& placement : selected->asset.placements) {
    if (stop.load()) return {};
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
    } catch (const std::exception& error) {
      // A synced placement may lack a local binding. Try the asset's other placements.
      reason = error.what();
    }
  }
  if (!recovered && !stop.load())
    spdlog::warn("Could not read asset {}: {}", source.asset_id, reason);
  if (recovered && recovered->asset.plaintext_sha256 == source.plaintext_sha256) return recovered;
  return {};
}

std::string title_prompt(const std::string& text) {
  auto end = std::min(std::size_t{2000}, text.size());
  while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
    --end;
  return "Give this PDF a concise descriptive title in its original language. "
         "Return only the title on one line.\n\n" +
         text.substr(0, end);
}

std::optional<std::string> generate_pdf_title(
    holder::platform::Db& db,
    holder::llm::RunnerClient* automatic_runner,
    const std::string& prompt,
    const std::atomic<bool>& stop
) {
  const auto config = holder::ai::AiLocalModelConfigRepo(db).get();
  if (config && config->fast_model) {
    const auto preferred = holder::llm::parse_runner_model_ref(*config->fast_model);
    if (preferred) {
      auto* runner = automatic_runner;
      std::unique_ptr<holder::llm::RunnerClient> manual;
      if (preferred->runner_id != holder::llm::RunnerRegistry::kAutoLocalRunnerId) {
        const auto record = holder::ai::AiRunnerRepo(db).get(preferred->runner_id);
        if (record) manual = holder::llm::make_manual_runner_client(*record);
        runner = manual.get();
      }
      if (runner) {
        if (auto title = runner->generate_local_suggestion(prompt, stop, preferred->model_name))
          return title;
      }
    }
  }
  return automatic_runner ? automatic_runner->generate_local_suggestion(prompt, stop)
                          : std::nullopt;
}

} // namespace

std::optional<PreparedExtraction> prepare_asset_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore& secrets,
    holder::git::GitOps& git,
    const ResourceRepo::AssetSource& source,
    const std::atomic<bool>& stop,
    ExtractionMode mode,
    std::optional<std::string_view> language
) {
  const holder::privacy::ProjectKeyScope keys;
  const auto activity = holder::core::activity().begin();
  const auto recovered = recover_extraction_asset(db, secrets, git, source, stop);
  if (!recovered) return std::nullopt;
  log_extraction_stage(source, "recovered source");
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
  log_extraction_stage(source, "finished extracting text");
  std::optional<holder::contract::DocumentTitle> title;
  if (pdf) {
    const auto& filename = recovered->asset.original_filename;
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
    title = holder::resource::resolve_document_title(evidence, stop);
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
    : worker_{} {
  try {
    worker_ = std::thread([this, database, &secrets] {
      run(database, secrets);
    });
    title_worker_ = std::thread(
        [this, database = std::move(database), &secrets, runner = std::move(title_runner)] {
          run_titles(database, secrets, runner.get());
        }
    );
  } catch (...) {
    stop_workers();
    throw;
  }
}

PdfExtractionWorker::~PdfExtractionWorker() { stop_workers(); }

void PdfExtractionWorker::stop_workers() {
  {
    const std::lock_guard lock(mutex_);
    stop_.store(true);
  }
  wake_.notify_one();
  title_wake_.notify_one();
  if (worker_.joinable()) worker_.join();
  if (title_worker_.joinable()) title_worker_.join();
}

void PdfExtractionWorker::run(
    const std::filesystem::path& database,
    holder::privacy::SecretStore& secrets
) {
  holder::git::RealGitOps git;
  constexpr auto retry_delay = std::chrono::minutes(5);
  // A failure may be passing, so the first retries come soon: 5 s, 20 s, 80 s, then 5 minutes.
  const auto retry_delay_after = [&](int failures) {
    auto delay = std::chrono::seconds(5);
    for (int i = 1; i < failures && delay < retry_delay; ++i)
      delay *= 4;
    return std::min<Clock::duration>(delay, retry_delay);
  };
  // Resources whose assets could not be looked up, and assets whose extraction failed or
  // has OCR left for later. An asset's retry doesn't touch its siblings.
  std::unordered_map<std::string, Clock::time_point> retry_after;
  struct AssetRetry {
    Clock::time_point due;
    std::string resource_id;
  };
  std::unordered_map<std::string, AssetRetry> asset_retries;
  std::unordered_map<std::string, int> failures;
  auto discover_after = Clock::time_point::max();
  while (!stop_.load()) {
    auto next = discover_after;
    for (const auto& [resource_id, due] : retry_after)
      next = std::min(next, due);
    for (const auto& [asset_id, retry] : asset_retries)
      next = std::min(next, retry.due);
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
    std::vector<std::pair<std::string, std::string>> assets_due;
    std::erase_if(asset_retries, [&](const auto& entry) {
      if (entry.second.due > now) return false;
      assets_due.emplace_back(entry.second.resource_id, entry.first);
      return true;
    });

    try {
      holder::platform::Db db;
      db.open(database, holder::platform::DbOpen::ExistingOnly);
      ResourceRepo repo(db);
      const auto extract = [&](const ResourceRepo::AssetSource& source) {
        if (stop_.load()) return;
        asset_retries.erase(source.asset_id);
        // Saved, with OCR of some pages left for later: not a failure.
        bool partial = false;
        try {
          const auto operation = source.media_type == "application/pdf"
                                     ? pdf_extraction_operation
                                     : holder::resource::image_ocr_operation;
          const auto deferred = holder::resource::deferred_ocr_revision(db, source, operation);
          if (!deferred && !holder::resource::needs_extraction(repo, source, operation)) {
            failures.erase(source.asset_id);
            queue_title(source);
            return;
          }
          spdlog::info("Starting text extraction for asset {}", source.asset_id);
          const auto result =
              prepare_asset_extraction(db, secrets, git, source, stop_, ExtractionMode::Background);
          if (result && !stop_.load()) {
            const holder::privacy::ProjectKeyScope keys;
            log_extraction_stage(source, "saving result");
            if (deferred) {
              partial = !result->deferred_ocr_pages.empty();
              if (!partial && holder::resource::complete_deferred_ocr(
                                  db,
                                  git,
                                  result->extraction,
                                  *deferred,
                                  result->ocr
                              )) {
                log_extraction_stage(source, "saved result");
                failures.erase(source.asset_id);
                queue_title(source);
                return;
              }
            } else if (holder::resource::save_extraction(
                           db,
                           git,
                           result->extraction,
                           result->ocr,
                           result->deferred_ocr_pages
                       )) {
              log_extraction_stage(source, "saved result");
              partial = !result->deferred_ocr_pages.empty();
              if (!partial) {
                failures.erase(source.asset_id);
                queue_title(source);
                return;
              }
            }
          }
        } catch (const std::exception& error) {
          spdlog::warn("Text extraction failed for asset {}: {}", source.asset_id, error.what());
        }
        if (stop_.load()) return;
        if (partial) {
          failures.erase(source.asset_id);
          asset_retries.insert_or_assign(
              source.asset_id,
              AssetRetry{Clock::now() + retry_delay, source.resource_id}
          );
          return;
        }
        const auto delay = retry_delay_after(++failures[source.asset_id]);
        spdlog::info(
            "Text extraction for asset {} will be retried in {} s",
            source.asset_id,
            std::chrono::duration_cast<std::chrono::seconds>(delay).count()
        );
        asset_retries.insert_or_assign(
            source.asset_id,
            AssetRetry{Clock::now() + delay, source.resource_id}
        );
      };
      const auto extract_asset = [&](const holder::model::Asset& asset,
                                     const std::string& project_id) {
        if (holder::resource::is_extractable(asset.media_type))
          extract(
              {project_id,
               asset.resource_id,
               asset.asset_id,
               asset.plaintext_sha256,
               asset.media_type}
          );
      };

      if (discover) {
        retry_after.clear();
        asset_retries.clear();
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
          for (const auto& asset : bundle->assets)
            extract_asset(asset, bundle->resource.project_id);
        }
        for (const auto& [resource_id, asset_id] : assets_due) {
          if (stop_.load()) break;
          if (resources.contains(resource_id)) continue;
          // The asset may have been removed or replaced since it failed.
          bool found = false;
          if (const auto bundle = repo.get_bundle(resource_id)) {
            for (const auto& asset : bundle->assets) {
              if (asset.asset_id != asset_id) continue;
              found = true;
              extract_asset(asset, bundle->resource.project_id);
            }
          }
          if (!found) failures.erase(asset_id);
        }
      }
    } catch (const std::exception& error) {
      spdlog::warn(
          "Could not look up assets for extraction; retrying in {} min: {}",
          retry_delay.count(),
          error.what()
      );
      if (discover) discover_after = Clock::now() + retry_delay;
      for (const auto& id : resources)
        retry_after.try_emplace(id, Clock::now() + retry_delay);
      // Requeue each asset on its own, so its siblings keep their own retry times.
      for (const auto& [resource_id, asset_id] : assets_due)
        asset_retries.try_emplace(asset_id, AssetRetry{Clock::now() + retry_delay, resource_id});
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

void PdfExtractionWorker::queue_title(const ResourceRepo::AssetSource& source) {
  if (source.media_type != "application/pdf") return;
  {
    const std::lock_guard lock(mutex_);
    pending_titles_.insert_or_assign(source.asset_id, source);
  }
  title_wake_.notify_one();
}

void PdfExtractionWorker::run_titles(
    const std::filesystem::path& database,
    holder::privacy::SecretStore& secrets,
    holder::llm::RunnerClient* runner
) {
  holder::git::RealGitOps git;
  std::set<std::pair<std::string, std::string>> attempted_models;
  while (!stop_.load()) {
    std::unique_lock lock(mutex_);
    title_wake_.wait(lock, [this] {
      return stop_.load() || !pending_titles_.empty();
    });
    if (stop_.load()) return;
    auto pending = std::exchange(pending_titles_, {});
    lock.unlock();
    try {
      holder::platform::Db db;
      db.open(database, holder::platform::DbOpen::ExistingOnly);
      for (const auto& [id, asset] : pending) {
        if (stop_.load()) return;
        try {
          const auto owner = ResourceRepo(db).get_bundle(asset.resource_id);
          if (!owner || owner->resource.project_id != asset.project_id) continue;
          const auto extractions = holder::resource::read_extractions(db, asset.project_id, id);
          const auto saved = std::ranges::find_if(extractions, [&](const auto& extraction) {
            return extraction.source.resource_id == asset.resource_id &&
                   extraction.source.plaintext_sha256 == asset.plaintext_sha256;
          });
          if (saved == extractions.end() ||
              (saved->title &&
               (saved->title->method == "user" || saved->title->method == "pdf_metadata")))
            continue;

          const holder::privacy::ProjectKeyScope keys;
          const auto activity = holder::core::activity().begin();
          bool inspected_metadata = false;
          std::optional<holder::contract::DocumentTitle> candidate;
          if (!holder::resource::pdf_metadata_checked(*owner, saved->source)) {
            if (const auto file = recover_extraction_asset(db, secrets, git, asset, stop_)) {
              const auto evidence = read_pdf_title_evidence(file->path);
              inspected_metadata = true;
              candidate = holder::resource::resolve_document_title(
                  {evidence.metadata, file->asset.original_filename, evidence.layout, {}},
                  stop_
              );
            }
          }
          if (!candidate && !saved->title) {
            const auto first_text = std::ranges::find_if(saved->pages, [](const auto& page) {
              return page.text.find_first_not_of(" \t\r\n\f\v") != std::string::npos;
            });
            if (first_text != saved->pages.end() &&
                attempted_models.emplace(id, asset.plaintext_sha256).second)
              candidate = holder::resource::resolve_document_title({}, stop_, [&] {
                return generate_pdf_title(db, runner, title_prompt(first_text->text), stop_);
              });
          }
          if (!stop_.load() && (candidate || inspected_metadata))
            holder::resource::save_document_title_evidence(
                db,
                git,
                asset.project_id,
                saved->source,
                candidate,
                inspected_metadata
            );
        } catch (const std::exception&) {
          spdlog::debug("PDF title enrichment did not complete for asset {}", id);
        }
      }
    } catch (const std::exception&) {
      spdlog::debug("PDF title discovery did not complete");
    }
  }
}

void PdfExtractionWorker::resource_changed(std::string resource_id) {
  {
    const std::lock_guard lock(mutex_);
    pending_.insert(std::move(resource_id));
  }
  wake_.notify_one();
}

} // namespace holder::extraction
