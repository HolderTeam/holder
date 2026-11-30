#pragma once

#include "api/generated/DaemonTypes.h"
#include "privacy/PrivacyError.h"

namespace holder::api {

// A secret store failure keeps its privacy code.
struct ProviderCredentialSecretFailure : holder::privacy::PrivacyError {
  using PrivacyError::PrivacyError;
};

} // namespace holder::api
