#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>

namespace holder::llm {

// The runner returns requests for tools. The caller handles them on the database worker.
struct ChatTurn {
  nlohmann::json messages = nlohmann::json::array();
  nlohmann::json tools = nlohmann::json::array();
  nlohmann::json calls = nlohmann::json::array();
  std::string thinking;
  // The runner sets the available input space from the installed model's metadata.
  std::size_t input_bytes = 0;
  bool final_answer = false;
  // Preserve the whole saved card even when the model lacks lookup support.
  bool replacement_body = false;
  bool context_exceeded = false;
};

} // namespace holder::llm
