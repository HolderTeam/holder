#pragma once

#include "api/generated/DaemonTypes.h"

namespace holder::api {

inline AliveResponse check_alive() { return {true}; }

} // namespace holder::api
