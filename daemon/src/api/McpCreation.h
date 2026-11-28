#pragma once

#include "platform/Db.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace holder::api::mcp {

// Persist a reservation before entering Core so a retry never repeats an uncertain write.
// Only object IDs and request digests are persisted. Full results are cached in memory.
class Creation {
 public:
  Creation(
      const std::filesystem::path& ledger,
      std::string_view agent,
      std::string_view project,
      std::string_view tool,
      std::string_view key,
      const nlohmann::json& arguments
  );

  const std::optional<nlohmann::json>& previous() const { return previous_; }
  void complete(
      const nlohmann::json& result,
      std::span<const std::string_view> receipt_fields,
      std::size_t result_size_limit
  );

 private:
  holder::platform::Db db_;
  std::string key_;
  std::optional<nlohmann::json> previous_;
};

} // namespace holder::api::mcp
