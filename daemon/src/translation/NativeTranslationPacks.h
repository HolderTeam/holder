#pragma once

#include "api/TranslationPreviewJobs.h"

#include <filesystem>

namespace holder::translation {

std::unique_ptr<holder::api::TranslationPreviewJobs> make_native_translation_jobs(
    const std::filesystem::path& data
);

} // namespace holder::translation
