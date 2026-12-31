#include "translation/BackgroundPdfTranslation.h"

#include "api/TranslationPreviewJobs.h"
#include "capi/Context.h"
#include "core/ActivityTracker.h"
#include "index/FtsIndexer.h"
#include "platform/DeviceConfigStore.h"
#include "privacy/ProjectKeyScope.h"
#include "resource/ResourceRepo.h"
#include "resource/TranslationStore.h"
#include "translation/LanguageDetection.h"

#include <spdlog/spdlog.h>

#include <utility>

namespace holder::translation {

BackgroundPdfTranslation::BackgroundPdfTranslation(
    std::filesystem::path database,
    api::TranslationPreviewJobs& jobs
)
    : thread_([this, database = std::move(database), &jobs] {
        run(database, jobs);
      }) {}

BackgroundPdfTranslation::~BackgroundPdfTranslation() {
  {
    const std::lock_guard lock(mutex_);
    stop_.store(true);
  }
  wake_.notify_one();
  thread_.join();
}

void BackgroundPdfTranslation::extraction_changed(std::optional<std::string> extraction_id) {
  const std::lock_guard lock(mutex_);
  if (extraction_id)
    pending_.insert(std::move(*extraction_id));
  else
    discover_ = true;
  wake_.notify_one();
}

void BackgroundPdfTranslation::run(
    const std::filesystem::path& database,
    api::TranslationPreviewJobs& jobs
) {
  while (!stop_.load()) {
    std::unique_lock lock(mutex_);
    wake_.wait(lock, [this] {
      return stop_.load() || discover_ || !pending_.empty();
    });
    if (stop_.load()) return;
    auto pending = std::exchange(pending_, {});
    const bool discover = std::exchange(discover_, false);
    lock.unlock();
    const auto activity = holder::core::activity().begin();
    try {
      holder::platform::Db db;
      db.open(database, holder::platform::DbOpen::ExistingOnly);
      holder::index::FtsIndexer fts(db);
      holder_context context(db, fts);
      holder::resource::ResourceRepo resources(db);
      if (discover)
        for (auto& id : resources.list_ids_of_type("extraction"))
          pending.insert(std::move(id));
      for (const auto& id : pending) {
        if (stop_.load()) return;
        try {
          const auto extraction = resources.get(id);
          if (!extraction) continue;
          const holder::privacy::ProjectKeyScope keys;
          for (const auto& refresh :
               holder::resource::pending_translation_titles(db, extraction->project_id, id)) {
            if (stop_.load()) return;
            if (const auto title = jobs.translate_title_in_background(
                    refresh.source_title,
                    refresh.target_language
                );
                title && !stop_.load())
              holder::resource::save_translation_title(
                  context,
                  extraction->project_id,
                  refresh,
                  *title
              );
          }
          const auto target = holder::core::primary_translation_language(extraction->project_id);
          const auto candidate = holder::resource::automatic_translation_source(
              db,
              extraction->project_id,
              id,
              target
          );
          if (!candidate) continue;
          auto source =
              pin_translation_source(db, extraction->project_id, id, std::nullopt, target);
          if (source.revision.revision_oid != candidate->revision_oid) continue;
          if (auto result = jobs.translate_in_background(std::move(source));
              result && !stop_.load() &&
              target == holder::core::primary_translation_language(extraction->project_id))
            holder::resource::save_automatic_translation(context, extraction->project_id, *result);
        } catch (const SourceLanguageError&) {
          // Short, mixed-language or unsupported text remains available for reviewed translation.
        } catch (const std::exception&) {
          spdlog::debug("Background translation did not complete for extraction {}", id);
        }
      }
    } catch (const std::exception&) {
      spdlog::debug("Background translation discovery did not complete");
    }
  }
}

} // namespace holder::translation
