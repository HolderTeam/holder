#pragma once

#include "api/HttpError.h"

namespace holder::api {

struct ExtractionNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};
struct ExtractionConflict : std::runtime_error {
  using std::runtime_error::runtime_error;
};
struct ExtractionUnprocessable : CodedError {
  explicit ExtractionUnprocessable(const std::string& message)
      : CodedError("extraction_unprocessable", message) {}
};
struct ExtractionUnavailable : CodedError {
  explicit ExtractionUnavailable(const std::string& message)
      : CodedError("extraction_unavailable", message) {}
};

} // namespace holder::api
