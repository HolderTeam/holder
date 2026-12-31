#pragma once

#include "platform/Db.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::api::mcp {

// Persist a reservation before entering Core so a retry never repeats an uncertain write.
// Only receipts and request digests are persisted. Full MCP results are cached in memory.
class Creation {
 public:
  enum class Mode { Reserve, ExistingOnly, Lookup };
  Creation(
      const std::filesystem::path& ledger,
      std::string_view agent,
      std::string_view project,
      std::string_view tool,
      std::string_view key,
      const nlohmann::json& arguments,
      Mode mode = Mode::Reserve
  );

  const std::optional<nlohmann::json>& previous() const { return previous_; }
  // A multi-card approval keeps its progress on disk only. Never cache its drafts.
  void checkpoint(const nlohmann::json& receipt);

  static const char* assignment_tool(const nlohmann::json& receipt);
  // Open an existing indexed plan without its original conversation or draft.
  Creation(const std::filesystem::path& ledger, const std::string& project, const std::string& id);

  // Only the local Assistant ledger opts in to a project history index.
  // Index the first checkpoint atomically. Retries keep the same entry.
  void start_assignment(
      const std::string& project,
      const std::string& id,
      const nlohmann::json& receipt
  );
  using Assignment = std::pair<std::string, nlohmann::json>;
  static std::vector<Assignment> assignments(
      const std::filesystem::path& ledger,
      const std::string& project,
      const std::string& cursor
  );
  // Only when Core has confirmed that no mutation took place.
  void release_unused();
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
