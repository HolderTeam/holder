#pragma once

#include "api/HttpError.h"

namespace holder::api {

struct OcrPackNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct OcrPackConflict : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct OcrPackUnavailable : CodedError {
  explicit OcrPackUnavailable(const std::string& message)
      : CodedError("ocr_pack_unavailable", message) {}
};

} // namespace holder::api
