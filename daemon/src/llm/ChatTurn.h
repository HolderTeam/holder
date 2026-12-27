#pragma once

#include <nlohmann/json.hpp>

namespace holder::llm {

// The runner returns requests for tools. The caller handles them on the database worker.
struct ChatTurn {
  nlohmann::json messages = nlohmann::json::array();
  nlohmann::json tools = nlohmann::json::array();
  nlohmann::json calls = nlohmann::json::array();
  std::string thinking;
  bool final_answer = false;
};

} // namespace holder::llm
