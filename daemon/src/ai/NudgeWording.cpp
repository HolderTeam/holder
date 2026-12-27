#include "ai/NudgeWording.h"

#include "core/ActivityTracker.h"
#include "llm/RunnerRegistry.h"
#include "platform/Db.h"

#include <spdlog/spdlog.h>

#include <utility>

namespace holder::ai {
namespace {

constexpr std::size_t kMaxWaiting = 32;

} // namespace

NudgeWording::NudgeWording(
    std::filesystem::path database,
    std::shared_ptr<holder::llm::RunnerClient> local_runner
)
    : database_(std::move(database)),
      local_runner_(std::move(local_runner)) {}

NudgeWording::~NudgeWording() {
  request_stop();
  worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
}

void NudgeWording::improve(NudgeCandidateInput input) {
  if (stop_.load()) return;
  if (waiting_.fetch_add(1) >= kMaxWaiting) {
    waiting_.fetch_sub(1);
    return;
  }
  worker_.submit([this, input = std::move(input)] {
    waiting_.fetch_sub(1);
    if (stop_.load()) return;
    const auto activity = holder::core::activity().begin();
    try {
      holder::platform::Db db;
      db.open(database_, holder::platform::DbOpen::ExistingOnly);
      holder::llm::RunnerRegistry registry(&db, local_runner_.get());
      NudgeService(db, &registry).improve_wording(input, stop_);
    } catch (const std::exception& error) {
      spdlog::warn("Could not improve a nudge's wording: {}", error.what());
    }
  });
}

} // namespace holder::ai
