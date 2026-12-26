#pragma once

#include "api/HttpError.h"

namespace holder::api {

// Failures of the GitHub routes, by the HTTP status each is answered with.
struct GitHubForbidden : CodedError {
  using CodedError::CodedError;
};

struct GitHubNotFound : CodedError {
  using CodedError::CodedError;
};

struct GitHubConflict : CodedError {
  using CodedError::CodedError;
};

struct GitHubFailed : CodedError {
  using CodedError::CodedError;
};

struct GitHubUnavailable : CodedError {
  using CodedError::CodedError;
};

} // namespace holder::api
