#pragma once

#include "llm/RunnerClient.h"
#include "model/Card.h"
#include "platform/Db.h"

#include <atomic>
#include <cstdint>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace holder::ai {

struct NudgeServiceTestAccess;

struct NudgeCandidateInput {
  std::string kind;
  std::string project_id;
  std::optional<std::string> card_id;
  std::int64_t created_at = 0;
  std::optional<std::string> basis_fingerprint;
  std::optional<std::string> basis_commit;
  nlohmann::json facts;
};

struct Nudge {
  std::string nudge_id;
  std::string kind;
  std::string project_id;
  std::optional<std::string> card_id;
  std::string title;
  std::string body;
  nlohmann::json meta_json = nlohmann::json::object();
  std::optional<std::string> basis_fingerprint;
  std::optional<std::string> basis_commit;
  std::int64_t created_at = 0;
  bool dismissed = false;
};

struct NudgeDecision {
  bool accepted{false};
  bool should_nudge{false};
  std::string reason;
  std::optional<Nudge> nudge;
  // Just saved with Holder's own wording, which a local model might better.
  bool wants_wording{false};
};

class NudgeService {
 public:
  explicit NudgeService(holder::platform::Db& db);

  // Saves the nudge at once, with Holder's own wording. Asks no model.
  NudgeDecision evaluate_and_record(const NudgeCandidateInput& input);

  // Gives the nudge saved for this candidate a local model's wording, unless it was dismissed or
  // what it is about has changed, before or while the model answered. Whether it did. The model
  // is the chosen fast one, or else local_runner's smallest.
  bool improve_wording(
      const NudgeCandidateInput& input,
      holder::llm::RunnerClient* local_runner,
      const std::atomic<bool>& stop
  );

  std::vector<Nudge> list(
      const std::string& project_id,
      const std::optional<std::string>& card_id = std::nullopt
  );

  bool dismiss(const std::string& nudge_id);

 private:
  friend struct NudgeServiceTestAccess;

  holder::platform::Db& db_;

  static bool is_placeholder_title(const std::string& title);
  static bool is_successful_push_status(const std::string& status);

  static NudgeDecision evaluate_candidate(const NudgeCandidateInput& input);
  static std::string build_nudge_title(const NudgeCandidateInput& input);
  static std::string build_nudge_body(const NudgeCandidateInput& input);
  // Empty when the model gives no usable title.
  std::vector<std::string> generate_title_suggestions(
      holder::llm::RunnerClient* local_runner,
      const NudgeCandidateInput& input,
      const std::atomic<bool>& stop
  ) const;
  // Nothing when the model gives no usable wording.
  std::optional<std::string> generate_nudge_body(
      holder::llm::RunnerClient* local_runner,
      const NudgeCandidateInput& input,
      const std::atomic<bool>& stop
  ) const;
  static std::string build_nudge_prompt(
      const NudgeCandidateInput& input,
      const std::string& deterministic_body,
      const std::string& context_summary
  );
  static std::string build_nudge_id(const NudgeCandidateInput& input);
  static std::string short_content_fingerprint(const std::string& content);
  static std::optional<std::string> access_load_card_body(
      holder::platform::Db& db,
      const std::string& project_id,
      const std::string& card_id
  );
  static std::vector<std::string> access_sibling_card_titles(
      holder::platform::Db& db,
      const std::string& project_id,
      const std::string& card_id
  );
  static std::vector<holder::model::Card> access_sibling_cards(
      holder::platform::Db& db,
      const std::string& project_id,
      const std::string& card_id
  );
  static std::string access_card_excerpt_line(
      holder::platform::Db& db,
      const std::string& project_id,
      const holder::model::Card& card
  );
  static std::vector<std::string> access_recent_project_card_excerpts(
      holder::platform::Db& db,
      const std::string& project_id,
      const std::optional<std::string>& exclude_card_id,
      std::size_t limit
  );
  static std::optional<std::string> current_card_fingerprint(
      holder::platform::Db& db,
      const std::string& project_id,
      const std::string& card_id
  );
  static std::optional<std::string> current_project_head_commit(
      holder::platform::Db& db,
      const std::string& project_id
  );
  static bool is_stale(holder::platform::Db& db, const Nudge& nudge);
};

} // namespace holder::ai
