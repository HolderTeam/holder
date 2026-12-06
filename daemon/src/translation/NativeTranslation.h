#pragma once

#include "translation/TranslationPreview.h"

#include <filesystem>

namespace holder::translation {

// The model is opened on the preview worker when it receives its first job.
TranslateSegments make_native_translation_engine(
    std::filesystem::path package,
    std::string archive_sha256 = {}
);

} // namespace holder::translation
