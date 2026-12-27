#pragma once

#include "ai/AssistantTools.h"

#include <atomic>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace holder::auth::chadjeopardy {

struct PlanModel {
  std::string id;
  std::string display_name;
};

struct PlanError : std::runtime_error {
  PlanError(std::string code, const char* message);
  std::string code;
};

class PlanClient {
 public:
  using Receive = std::function<void(long status, std::string_view chunk)>;
  using Progress = std::function<void()>;
  using Transport = std::function<long(
      const std::string& url,
      const std::string& access_token,
      const std::optional<std::string>& body,
      const Receive& receive,
      const std::atomic<bool>* stopping,
      const Progress& progress
  )>;
  using TextDelta = std::function<void(std::string_view)>;

  explicit PlanClient(Transport transport = {});
  std::vector<PlanModel> models(
      const std::string& access_token,
      const std::atomic<bool>* stopping = nullptr
  ) const;
  std::string run(
      const std::string& access_token,
      const std::string& model,
      const std::string& prompt,
      const TextDelta& on_delta,
      const std::atomic<bool>* stopping = nullptr,
      const holder::ai::AssistantTools* tools = nullptr
  ) const;

 private:
  Transport request_;
};

} // namespace holder::auth::chadjeopardy
