#pragma once

#include "api/HttpError.h"
#include "api/generated/DaemonTypes.h"

namespace holder::api {

struct ProviderSignInNotFound : CodedError {
  explicit ProviderSignInNotFound(const std::string& message)
      : CodedError("not_found", message) {}
};

struct ProviderSignInUnavailable : CodedError {
  explicit ProviderSignInUnavailable(const std::string& message)
      : CodedError("provider_sign_in_unavailable", message) {}

  ProviderSignInUnavailable(const char* error_code, const std::string& message)
      : CodedError(error_code, message) {}
};

struct ProviderPlanUnavailable : CodedError {
  using CodedError::CodedError;
};

struct ProviderSignInConflict : CodedError {
  explicit ProviderSignInConflict(const std::string& message)
      : CodedError("provider_sign_in_pending", message) {}
};

} // namespace holder::api
