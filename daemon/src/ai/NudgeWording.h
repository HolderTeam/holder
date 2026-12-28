#pragma once

#include "ai/NudgeService.h"
#include "core/SerialExecutor.h"
#include "llm/RunnerClient.h"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>

namespace holder::ai {

// Asks the local model for better wording than a saved nudge's own, one nudge at a time on a
// thread of its own, so nothing waits for the model.
class NudgeWording {
 public:
  NudgeWording(
      std::filesystem::path database,
      std::shared_ptr<holder::llm::RunnerClient> local_runner
  );
  ~NudgeWording();
  NudgeWording(const NudgeWording&) = delete;
  NudgeWording& operator=(const NudgeWording&) = delete;

  // With many already waiting, the nudge keeps the wording it has.
  void improve(NudgeCandidateInput input);
  // Gives up the one being worded and those waiting; they keep the wording they have.
  void request_stop() { stop_.store(true); }

 private:
  std::filesystem::path database_;
  std::shared_ptr<holder::llm::RunnerClient> local_runner_;
  std::atomic<bool> stop_{false};
  std::atomic<std::size_t> waiting_{0};
  holder::core::SerialExecutor worker_{"nudge-wording"}; // last: it uses the rest
};

} // namespace holder::ai
