#include "core/ConcurrencyProfilePolicy.h"

namespace holder::core {

holder::api::ConcurrencyProfile concurrency_profile_for_caste(Caste caste) {
  holder::api::ConcurrencyProfile profile;
  // Workers mostly wait, on a network, a disk or a model, so there can be more than cores.
  if (caste == Caste::Mini) {
    profile.io_threads = 1;
    profile.general_workers = 4;
    profile.background_limit = 2;
  } else if (caste == Caste::User) {
    profile.io_threads = 1;
    profile.general_workers = 6;
    profile.background_limit = 3;
    profile.sync_workers = 3;
    profile.model_workers = 3;
  } else if (dev_or_above.contains(caste)) {
    profile.io_threads = 2;
    profile.general_workers = 8;
    profile.background_limit = 4;
    profile.sync_workers = 4;
    profile.model_workers = 4;
  }
  return profile;
}

} // namespace holder::core
