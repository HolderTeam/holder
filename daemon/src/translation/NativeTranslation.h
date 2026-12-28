#pragma once

#include "translation/TranslationPreview.h"

#include <filesystem>
#include <memory>
#include <mutex>

namespace holder::translation {

struct ModelPublication {
  // Protects opening a managed model against a replacement of its directory.
  std::mutex mutex;
  std::size_t generation = 0;
};

bool native_translation_gpu_available();

// The model is opened on the preview worker when it receives its first job.
TranslateSegments make_native_translation_engine(
    std::filesystem::path package,
    std::string archive_sha256 = {},
    std::shared_ptr<ModelPublication> publication = {}
);

} // namespace holder::translation
