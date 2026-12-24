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
};

struct ProviderPlanUnavailable : CodedError {
  using CodedError::CodedError;
};

} // namespace holder::api
