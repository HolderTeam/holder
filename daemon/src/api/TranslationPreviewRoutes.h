#pragma once

#include "api/HttpError.h"

namespace holder::api {

struct TranslationPreviewNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct TranslationPreviewUnavailable : CodedError {
  explicit TranslationPreviewUnavailable(const std::string& message)
      : CodedError("translation_preview_unavailable", message) {}
};

} // namespace holder::api
