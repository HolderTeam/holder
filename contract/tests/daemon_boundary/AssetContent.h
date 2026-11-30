#pragma once

#include "api/support/StorageErrors.h"

#include <stdexcept>

namespace holder::api {
struct AssetContentNotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};
} // namespace holder::api
