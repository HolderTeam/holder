#include "api/TranslationPreviewJobs.h"

#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractJson.h"
#include "api/support/HttpBodyLimits.h"
#include "core/ActivityTracker.h"
#include "identity/Uuid.h"
#include "translation/LanguageAction.h"
#include "translation/LanguageDetection.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace holder::api {
namespace {

bool matches_pair(
    const TranslationPack& pack,
    const std::optional<std::string>& source,
    std::string_view target
) {
  return source && pack.source_language == holder::translation::model_language(*source) &&
         pack.target_language == target;
}

constexpr std::size_t max_jobs = 8;
constexpr std::size_t max_text_bytes = 16U * 1024 * 1024;
constexpr auto result_lifetime = std::chrono::minutes(10);

bool text_fits(const auto& pages) {
  std::size_t remaining = max_text_bytes;
  for (const auto& page : pages) {
    if (page.text.size() > remaining) return false;
    remaining -= page.text.size();
  }
  return true;
}

} // namespace

TranslationPreviewJobs::TranslationPreviewJobs(
    holder::translation::TranslateSegments engine,
    std::unique_ptr<TranslationPackService> packs,
    bool manual_model
)
    : engine_(std::move(engine)),
      packs_(std::move(packs)),
      manual_model_(manual_model) {
  if (!engine_) throw std::invalid_argument("A translation engine is required");
}

TranslationPreviewJobs::~TranslationPreviewJobs() { stop(); }

void TranslationPreviewJobs::request_stop() {
  stop_.store(true);
  {
    const std::lock_guard lock(mutex_);
    for (const auto& entry : jobs_)
      entry.second.cancelled->store(true);
  }
  if (packs_) packs_->request_stop();
}

void TranslationPreviewJobs::stop() {
  request_stop();
  worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  if (packs_) packs_->stop();
  const std::lock_guard lock(mutex_);
  jobs_.clear();
  engine_ = {};
}

void TranslationPreviewJobs::require_ready(const TranslationPreviewRequest& request) const {
  if (stop_.load()) throw TranslationPreviewUnavailable("The translation service is shutting down");
  if (!packs_ || manual_model_) return;
  const auto catalog = packs_->catalog();
  if (std::ranges::any_of(catalog.packs, [](const auto& pack) {
        return pack.status == "installed";
      }))
    return;
  for (const auto& pack : catalog.packs) {
    if (pack.error && matches_pair(pack, request.source_language, request.target_language))
      throw TranslationPreviewUnavailable(*pack.error);
  }
  throw TranslationPreviewUnavailable("No translation model is ready");
}

std::optional<holder::contract::NewTranslation> TranslationPreviewJobs::translate_in_background(
    holder::translation::PinnedTranslationSource source
) {
  if (stop_.load() || !automatic_translation_enabled() || !text_fits(source.pages))
    return std::nullopt;
  source.source_language = holder::translation::resolve_source_language(source.pages, stop_);
  if (!std::ranges::any_of(packs_->catalog().packs, [&](const auto& pack) {
        return pack.status == "installed" &&
               matches_pair(pack, source.source_language, source.target_language);
      }))
    return std::nullopt;
  return worker_.call(
      [this,
       source = std::move(source)]() mutable -> std::optional<holder::contract::NewTranslation> {
        if (stop_.load()) return std::nullopt;
        auto result = holder::translation::prepare_translation(std::move(source), engine_, stop_);
        if (stop_.load() || !text_fits(result.pages) ||
            contract_json::encode(result).dump().size() > support::translation_save_body_limit)
          return std::nullopt;
        return result;
      }
  );
}

TranslationPackCatalog list_translation_packs(TranslationPreviewJobs* jobs) {
  return jobs && jobs->packs() ? jobs->packs()->catalog() : TranslationPackCatalog{};
}

TranslationPack install_translation_pack(TranslationPreviewJobs* jobs, std::string pack_id) {
  if (!jobs || !jobs->packs())
    throw TranslationPreviewUnavailable("Translation pack installation is unavailable");
  return jobs->packs()->install(pack_id);
}

void TranslationPreviewJobs::prune() {
  const auto now = Clock::now();
  std::erase_if(jobs_, [now](const auto& item) {
    const auto& expires = item.second.expires;
    return expires && *expires <= now;
  });
}

TranslationPreviewJob TranslationPreviewJobs::enqueue(
    std::string project_id,
    holder::translation::PinnedTranslationSource source
) {
  if (!text_fits(source.pages))
    throw std::invalid_argument("The extraction is too large for a preview");
  const std::lock_guard lock(mutex_);
  if (stop_.load()) throw TranslationPreviewUnavailable("The translation service is shutting down");
  prune();
  if (jobs_.size() >= max_jobs)
    throw TranslationPreviewUnavailable("Too many translation preview jobs");
  const auto id = holder::identity::uuid_v4();
  const TranslationPreviewJob queued{id, "queued", std::nullopt, std::nullopt};
  jobs_.emplace(id, Job{std::move(project_id), queued, std::nullopt, std::move(source)});
  try {
    auto activity = std::make_shared<holder::core::ActivityTracker::Scope>(
        holder::core::activity().begin()
    );
    worker_.submit([this, id, activity = std::move(activity)] {
      (void)activity;
      run(id);
    });
  } catch (...) {
    jobs_.erase(id);
    throw;
  }
  return queued;
}

void TranslationPreviewJobs::run(const std::string& id) {
  std::shared_ptr<std::atomic<bool>> cancelled;
  holder::translation::PinnedTranslationSource source;
  {
    const std::lock_guard lock(mutex_);
    const auto job = jobs_.find(id);
    if (stop_.load() || job == jobs_.end()) return;
    job->second.state.status = "running";
    cancelled = job->second.cancelled;
    source = std::move(job->second.source);
  }
  TranslationPreviewJob outcome{id, "failed", std::nullopt, std::nullopt};
  try {
    auto* trace = source.source_language ? nullptr : &outcome.planning_trace.emplace();
    auto preview =
        holder::translation::prepare_translation(std::move(source), engine_, *cancelled, trace);
    if (cancelled->load()) return;
    if (!text_fits(preview.pages)) {
      outcome.error = "The translated text is too large for a preview";
    } else if (contract_json::encode(preview).dump().size() >
               support::translation_save_body_limit) {
      outcome.error = "The translation is too large to save";
    } else {
      outcome.status = "completed";
      outcome.result = std::move(preview);
    }
  } catch (const holder::translation::SentenceTooLong& error) {
    outcome.error = error.what();
  } catch (const holder::translation::SourceLanguageError& error) {
    outcome.error = error.what();
  } catch (...) {
    // Engine errors can contain private input or service details.
    outcome.error = "The translation engine could not complete the preview";
  }
  const std::lock_guard lock(mutex_);
  const auto job = jobs_.find(id);
  if (job == jobs_.end()) return;
  job->second.state = std::move(outcome);
  job->second.expires = Clock::now() + result_lifetime;
}

TranslationPreviewJob TranslationPreviewJobs::get(
    const std::string& project_id,
    const std::string& job_id
) {
  const std::lock_guard lock(mutex_);
  prune();
  const auto job = jobs_.find(job_id);
  if (job == jobs_.end() || job->second.project_id != project_id)
    throw TranslationPreviewNotFound("Translation preview job not found");
  return job->second.state;
}

bool TranslationPreviewJobs::discard(const std::string& project_id, const std::string& job_id) {
  const std::lock_guard lock(mutex_);
  prune();
  const auto job = jobs_.find(job_id);
  if (job == jobs_.end() || job->second.project_id != project_id) return false;
  job->second.cancelled->store(true);
  jobs_.erase(job);
  return true;
}

TranslationPreviewJob start_translation_preview(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    std::string project_id,
    TranslationPreviewRequest request
) {
  if (!jobs) throw TranslationPreviewUnavailable("No translation model is ready");
  jobs->require_ready(request);
  try {
    auto source = holder::translation::pin_translation_source(
        db,
        project_id,
        request.extraction_id,
        request.source_language,
        request.target_language
    );
    return jobs->enqueue(std::move(project_id), std::move(source));
  } catch (const holder::contract::NotFound& error) {
    throw TranslationPreviewNotFound(error.what());
  } catch (const holder::contract::InvalidArgument& error) {
    throw std::invalid_argument(error.what());
  } catch (const holder::contract::KeyMissing& error) {
    throw TranslationPreviewUnavailable(error.what());
  } catch (const holder::contract::KeyringUnavailable& error) {
    throw TranslationPreviewUnavailable(error.what());
  }
}

TranslationPreviewJob get_translation_preview_job(
    TranslationPreviewJobs* jobs,
    std::string project_id,
    std::string job_id
) {
  if (!jobs) throw TranslationPreviewNotFound("Translation preview job not found");
  return jobs->get(project_id, job_id);
}

TranslationPreviewDiscard discard_translation_preview(
    TranslationPreviewJobs* jobs,
    std::string project_id,
    std::string job_id
) {
  return {jobs && jobs->discard(project_id, job_id)};
}

} // namespace holder::api
