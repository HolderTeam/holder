#pragma once

#include "llm/RunnerClient.h"

#include <atomic>
#include <chrono>
#include <optional>
#include <string>

namespace holder::platform {
class Db;
}

namespace holder::ai {

// Asks the chosen fast model, on whichever runner has it, or failing that automatic_runner's
// smallest. Each makes its own checks and has this long, so no runner needs to be probed first.
std::optional<std::string> ask_fast_model(
    holder::platform::Db& db,
    holder::llm::RunnerClient* automatic_runner,
    const std::string& prompt,
    const std::atomic<bool>& stop,
    std::chrono::milliseconds timeout = holder::llm::RunnerClient::kSuggestionTimeout
);

} // namespace holder::ai
