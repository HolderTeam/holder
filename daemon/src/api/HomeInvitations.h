#pragma once

#include "api/HttpError.h"

namespace holder::api {

// Failures of the routes for adding a device, by the HTTP status each is answered with.
struct HomeInvitationNotFound : CodedError {
  using CodedError::CodedError;
};

struct HomeInvitationConflict : CodedError {
  using CodedError::CodedError;
};

struct HomeInvitationsUnavailable : CodedError {
  using CodedError::CodedError;
};

} // namespace holder::api
