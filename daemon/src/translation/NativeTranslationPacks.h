#pragma once

#include "api/TranslationPreviewJobs.h"

#include <filesystem>

namespace holder::translation {

struct ModelPublication;

std::filesystem::path managed_translation_model_path(const std::filesystem::path& data);
std::string_view managed_translation_model_checksum();
std::unique_ptr<holder::api::TranslationPackService> make_native_translation_packs(
    const std::filesystem::path& data,
    std::shared_ptr<ModelPublication> publication
);

} // namespace holder::translation
