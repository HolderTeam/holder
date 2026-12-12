#pragma once

#include "translation/TranslationPreview.h"

#include <filesystem>
#include <memory>
#include <mutex>

namespace holder::translation {

// The two Portuguese packages have identical inference files. Keep regional
// tags on the document while selecting one shared download.
inline std::string_view model_language(std::string_view source) {
  return source == "pt-BR" || source == "pt-PT" ? "pt" : source;
}

struct ModelPublication {
  // Protects opening a managed model against a replacement of its directory.
  std::mutex mutex;
  std::size_t generation = 0;
};

// The model is opened on the preview worker when it receives its first job.
TranslateSegments make_native_translation_engine(
    std::filesystem::path package,
    std::string archive_sha256 = {},
    std::shared_ptr<ModelPublication> publication = {}
);

} // namespace holder::translation
