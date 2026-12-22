#include "platform/UserWork.h"

#include <memory>
#include <mutex>
#include <utility>

namespace holder::platform {
namespace {

using Check = std::function<bool()>;

std::mutex& user_work_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::shared_ptr<const Check>& registered_user_work() {
  static std::shared_ptr<const Check> check;
  return check;
}

} // namespace

void set_user_work(std::function<bool()> waiting) {
  auto next = waiting ? std::make_shared<const Check>(std::move(waiting)) : nullptr;
  std::shared_ptr<const Check> previous;
  {
    std::lock_guard lock(user_work_mutex());
    previous = std::exchange(registered_user_work(), std::move(next));
  }
  // Released after unlocking, once calls in progress finish: a host's destructor may register
  // another check.
}

bool user_work_waiting() {
  std::shared_ptr<const Check> check;
  {
    std::lock_guard lock(user_work_mutex());
    check = registered_user_work();
  }
  if (!check) return false;
  try {
    return (*check)();
  } catch (...) {
    return false;
  }
}

} // namespace holder::platform
