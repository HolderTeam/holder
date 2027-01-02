#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace holder::ai {

struct LookupError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Reserve space in the 128,000-byte request for the final instruction and
// provider-specific fields that disable tools, even in a long conversation.
inline constexpr std::size_t kLookupRequestBytes = 128000;
inline constexpr std::size_t kLookupTurnBytes = kLookupRequestBytes - 256;
inline constexpr char kFinishLookups[] =
    "No more lookups are available. Answer now using only the results shown. "
    "Do not request more tools or invent missing details. Mark any missing items as unknown.";

inline constexpr char kOmittedLookup[] = R"({"error":"Unread due to size limit"})";

struct LookupResult {
  std::string output;
  std::string message{};
  std::string skipped{};
};

// One invocation of an assistant. Providers translate the same functions into their
// own wire formats. Only the daemon knows which project the functions operate on.
struct AssistantTools {
  nlohmann::json functions;
  std::string instructions;
  std::function<void()> check_access;
  std::function<LookupResult(std::string_view, const nlohmann::json&)> call;
  // Check after a batch of calls. The next request can only finish the answer.
  std::function<bool()> exhausted = [] {
    return false;
  };
  std::function<void(std::string)> progress = [](std::string) {
  };
  // Intermediate replies can contain abandoned suggestions. Never parse them as a plan.
  bool final_text_only = false;
};

} // namespace holder::ai
