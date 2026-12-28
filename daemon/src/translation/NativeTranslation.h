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

using NativeTranslateSegments = std::function<EngineResult(
    std::span<const TranslationSegment>,
    std::string_view,
    std::string_view,
    const std::atomic<bool>&,
    bool allow_gpu
)>;

// The model is opened on the translation worker when it receives its first job.
NativeTranslateSegments make_native_translation_engine(
    std::filesystem::path package,
    std::string archive_sha256 = {},
    std::shared_ptr<ModelPublication> publication = {}
);

} // namespace holder::translation
