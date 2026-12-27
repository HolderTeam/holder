#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::ai {

struct LookupError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// One invocation of an assistant. Providers translate the same functions into their
// own wire formats. Only the daemon knows which project the functions operate on.
struct AssistantTools {
  nlohmann::json functions;
  std::string instructions;
  std::function<void()> check_access;
  std::function<std::string(std::string_view, const nlohmann::json&)> call;
  // Check after a batch of calls. The next request can only finish the answer.
  std::function<bool()> exhausted = [] {
    return false;
  };
};

} // namespace holder::ai
