#include "api/TranslationPreviewJobs.h"

#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractJson.h"
#include "api/support/HttpBodyLimits.h"
#include "core/ActivityTracker.h"
#include "identity/Uuid.h"

#include <memory>
#include <utility>

namespace holder::api {
namespace {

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

TranslationPreviewJobs::TranslationPreviewJobs(holder::translation::TranslateSegments engine)
    : engine_(std::move(engine)) {
  if (!engine_) throw std::invalid_argument("A translation engine is required");
}

TranslationPreviewJobs::~TranslationPreviewJobs() { stop(); }

void TranslationPreviewJobs::request_stop() { stop_.store(true); }

void TranslationPreviewJobs::stop() {
  request_stop();
  worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  const std::lock_guard lock(mutex_);
  jobs_.clear();
  engine_ = {};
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
  jobs_.emplace(id, Job{std::move(project_id), queued, std::nullopt});
  try {
    auto activity = std::make_shared<holder::core::ActivityTracker::Scope>(
        holder::core::activity().begin()
    );
    worker_.submit([this, id, source = std::move(source), activity = std::move(activity)](
                   ) mutable {
      (void)activity;
      run(id, std::move(source));
    });
  } catch (...) {
    jobs_.erase(id);
    throw;
  }
  return queued;
}

void TranslationPreviewJobs::run(
    const std::string& id,
    holder::translation::PinnedTranslationSource source
) {
  {
    const std::lock_guard lock(mutex_);
    if (stop_.load()) return;
    jobs_.at(id).state.status = "running";
  }
  TranslationPreviewJob outcome{id, "failed", std::nullopt, std::nullopt};
  try {
    auto preview = holder::translation::prepare_translation(std::move(source), engine_, stop_);
    if (stop_.load()) return;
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
  } catch (...) {
    // Engine errors can contain private input or service details.
    outcome.error = "The translation engine could not complete the preview";
  }
  const std::lock_guard lock(mutex_);
  auto& job = jobs_.at(id);
  job.state = std::move(outcome);
  job.expires = Clock::now() + result_lifetime;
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

TranslationPreviewJob start_translation_preview(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    std::string project_id,
    TranslationPreviewRequest request
) {
  if (!jobs) throw TranslationPreviewUnavailable("No translation engine is configured");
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

} // namespace holder::api
