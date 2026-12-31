#include "api/TranslationPreviewJobs.h"

#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractJson.h"
#include "api/support/HttpBodyLimits.h"
#include "core/ActivityTracker.h"
#include "identity/Uuid.h"
#include "platform/DeviceConfigStore.h"
#include "privacy/ProjectKeyScope.h"
#include "project/ProjectRepo.h"
#include "resource/ResourceRepo.h"
#include "resource/TranslationStore.h"
#include "translation/LanguageAction.h"
#include "translation/LanguageDetection.h"

#include <algorithm>
#include <memory>
#include <set>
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

AutomaticPdfTranslationNeeds model_needs(
    const holder::translation::PageTranslationPlan& plan,
    const std::string& target,
    const TranslationPackCatalog& catalog
) {
  AutomaticPdfTranslationNeeds needs{target, {}, {}};
  for (const auto& [language, indices] : plan.batches) {
    const auto pack = std::ranges::find_if(catalog.packs, [&](const auto& candidate) {
      return matches_pair(candidate, language, target);
    });
    if (pack == catalog.packs.end()) {
      needs.unsupported_languages.push_back(language);
    } else if (pack->status != "installed" &&
               std::ranges::find(needs.missing_packs, pack->pack_id) == needs.missing_packs.end()) {
      needs.missing_packs.push_back(pack->pack_id);
    }
  }
  return needs;
}

} // namespace

TranslationPreviewJobs::TranslationPreviewJobs(
    holder::translation::TranslateSegments engine,
    std::unique_ptr<TranslationPackService> packs,
    bool manual_model,
    bool (*gpu_probe)(),
    holder::translation::TranslateSegments reviewed_engine
)
    : engine_(std::move(engine)),
      reviewed_engine_(std::move(reviewed_engine)),
      packs_(std::move(packs)),
      manual_model_(manual_model),
      gpu_available_(gpu_probe) {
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
  reviewed_engine_ = {};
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
  auto plan = holder::translation::plan_page_translation(source, stop_);
  if (plan.batches.empty()) return std::nullopt;
  auto needs = model_needs(plan, source.target_language, packs_->catalog());
  if (!needs.missing_packs.empty() || !needs.unsupported_languages.empty()) return std::nullopt;
  return worker_.call(
      [this, source = std::move(source), plan = std::move(plan)](
      ) mutable -> std::optional<holder::contract::NewTranslation> {
        if (stop_.load()) return std::nullopt;
        auto result =
            holder::translation::translate_planned_pages(std::move(source), plan, engine_, stop_);
        if (stop_.load() || !text_fits(result.pages) ||
            contract_json::encode(result).dump().size() > support::translation_save_body_limit)
          return std::nullopt;
        return result;
      }
  );
}

AutomaticPdfTranslationNeeds TranslationPreviewJobs::translation_needs(
    const holder::translation::PinnedTranslationSource& source
) const {
  if (!automatic_translation_enabled() || !text_fits(source.pages))
    return {source.target_language, {}, {}};
  return model_needs(
      holder::translation::plan_page_translation(source, stop_),
      source.target_language,
      packs_->catalog()
  );
}

std::optional<std::string> TranslationPreviewJobs::translate_title_in_background(
    std::string title,
    std::string target
) {
  if (stop_.load() || !automatic_translation_enabled()) return std::nullopt;
  return worker_.call([this, title = std::move(title), target = std::move(target)] {
    return holder::translation::translate_document_title(title, target, engine_, stop_);
  });
}

void TranslationPreviewJobs::on_primary_language_changed(std::function<void()> notify) {
  const std::lock_guard lock(mutex_);
  primary_language_changed_ = std::move(notify);
}

void TranslationPreviewJobs::primary_language_changed() {
  std::function<void()> notify;
  {
    const std::lock_guard lock(mutex_);
    notify = primary_language_changed_;
  }
  if (notify) notify();
}

TranslationGpuSettings get_translation_gpu_settings(TranslationPreviewJobs* jobs) {
  return {holder::core::translation_gpu_enabled(), jobs && jobs->gpu_available()};
}

TranslationGpuSettings set_translation_gpu_enabled(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    TranslationGpuPreference request
) {
  holder::core::set_translation_gpu_enabled(db, request.enabled);
  return get_translation_gpu_settings(jobs);
}

PrimaryTranslationSettings get_primary_translation_language(TranslationPreviewJobs* jobs) {
  std::set<std::string> languages{"en"};
  if (jobs && jobs->packs()) {
    for (const auto& pack : jobs->packs()->catalog().packs)
      languages.insert(pack.target_language);
  }
  PrimaryTranslationSettings settings{
      holder::core::primary_translation_language(),
      {languages.begin(), languages.end()},
      {}
  };
  for (const auto& [project_id, language] : holder::core::project_translation_languages())
    settings.project_languages.push_back({project_id, language});
  return settings;
}

PrimaryTranslationSettings set_project_translation_language(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    std::string project_id,
    ProjectTranslationLanguage request
) {
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project || project->project_id != project_id)
    throw TranslationPreviewNotFound("Project not found");
  const auto supported = get_primary_translation_language(jobs).supported_languages;
  if (request.language && std::ranges::find(supported, *request.language) == supported.end())
    throw std::invalid_argument("Unsupported Primary translation language");
  if (holder::core::set_project_translation_language(db, project_id, request.language) && jobs)
    jobs->primary_language_changed();
  return get_primary_translation_language(jobs);
}

PrimaryTranslationSettings set_primary_translation_language(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    PrimaryTranslationLanguage request
) {
  auto settings = get_primary_translation_language(jobs);
  if (std::ranges::find(settings.supported_languages, request.language) ==
      settings.supported_languages.end())
    throw std::invalid_argument("Unsupported Primary translation language");
  if (holder::core::set_primary_translation_language(
          db,
          std::move(request.language),
          request.seed_if_unset
      ) &&
      jobs)
    jobs->primary_language_changed();
  settings.language = holder::core::primary_translation_language();
  return settings;
}

AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
    holder::platform::Db& db,
    TranslationPreviewJobs* jobs,
    std::string project_id,
    std::string extraction_id
) {
  const auto target = holder::core::primary_translation_language(project_id);
  const auto extraction = holder::resource::ResourceRepo(db).get(extraction_id);
  if (!extraction || extraction->project_id != project_id || extraction->type != "extraction")
    throw TranslationPreviewNotFound("Saved extraction not found in this project");
  try {
    if (jobs && jobs->automatic_translation_enabled() &&
        holder::translation::source_language_detection_enabled()) {
      const holder::privacy::ProjectKeyScope keys;
      if (holder::resource::automatic_translation_source(db, project_id, extraction_id, target)) {
        auto source = holder::translation::pin_translation_source(
            db,
            project_id,
            extraction_id,
            std::nullopt,
            target
        );
        return jobs->translation_needs(source);
      }
    }
  } catch (const holder::contract::NotFound& error) {
    throw TranslationPreviewNotFound(error.what());
  } catch (const holder::contract::InvalidArgument&) {
    // Blank extractions need no model.
  } catch (const holder::translation::SourceLanguageError&) {
    // An inconclusive scan can still be translated manually.
  }
  return {target, {}, {}};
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
    // The experimental engine is limited to the pages of a reviewed preview.
    auto preview = holder::translation::prepare_translation(
        std::move(source),
        reviewed_engine_ ? reviewed_engine_ : engine_,
        *cancelled,
        trace,
        &engine_
    );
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
