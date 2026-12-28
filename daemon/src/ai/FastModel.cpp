#include "ai/FastModel.h"

#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiRunnerRepo.h"
#include "llm/RunnerModelRef.h"
#include "llm/RunnerRegistry.h"

#include <memory>

namespace holder::ai {

std::optional<std::string> ask_fast_model(
    holder::platform::Db& db,
    holder::llm::RunnerClient* automatic_runner,
    const std::string& prompt,
    const std::atomic<bool>& stop,
    std::chrono::milliseconds timeout
) {
  const auto config = AiLocalModelConfigRepo(db).get();
  if (config && config->fast_model) {
    const auto preferred = holder::llm::parse_runner_model_ref(*config->fast_model);
    if (preferred) {
      auto* runner = automatic_runner;
      std::unique_ptr<holder::llm::RunnerClient> manual;
      if (preferred->runner_id != holder::llm::RunnerRegistry::kAutoLocalRunnerId) {
        const auto record = AiRunnerRepo(db).get(preferred->runner_id);
        if (record) manual = holder::llm::make_manual_runner_client(*record);
        runner = manual.get();
      }
      if (runner) {
        if (auto answer =
                runner->generate_local_suggestion(prompt, stop, preferred->model_name, timeout))
          return answer;
      }
    }
  }
  return automatic_runner
             ? automatic_runner->generate_local_suggestion(prompt, stop, std::nullopt, timeout)
             : std::nullopt;
}

} // namespace holder::ai
