#pragma once

#include "model/Milestone.h"
#include "platform/Db.h"

#include <optional>
#include <string>
#include <vector>

namespace holder::card {

struct MilestonePosition {
  long long sort_key;
  std::string milestone_id;
};

enum class MeetingSection { Recorded, Unconfirmed, Upcoming };

struct PersonMilestoneQuery {
  std::optional<std::string> role;
  std::optional<std::string> counterpart_id;
  std::optional<std::string> outcome;
  std::optional<std::string> kind;
  std::optional<std::string> date_role;
  std::optional<std::string> first_day;
  std::optional<std::string> last_day;
  std::optional<long long> first_instant;
  std::optional<long long> last_instant;
  std::optional<MilestonePosition> after;
  // Briefing sections split planned starts at as_of and exclude recorded occurrences.
  std::optional<MeetingSection> meeting_section = std::nullopt;
};

struct PersonMilestonePage {
  std::vector<holder::model::Milestone> items;
  std::optional<MilestonePosition> next;
};

class MilestoneRepo {
 public:
  explicit MilestoneRepo(holder::platform::Db& db);

  // Replaces card_id's whole milestone set with `milestones` (delete-then-insert), matching
  // TagRepo::set_tags_for_card -- milestones are rebuilt from front matter each write, so a
  // milestone removed from the file must disappear from the index too, not just get upserted.
  void replace_for_card(
      const std::string& project_id,
      const std::string& card_id,
      const std::vector<holder::model::Milestone>& milestones
  );

  void delete_for_card(const std::string& project_id, const std::string& card_id);

  std::vector<holder::model::Milestone> list_for_card(
      const std::string& project_id,
      const std::string& card_id
  ) const;

  PersonMilestonePage list_for_person(
      const std::string& project_id,
      const std::string& identity_id,
      const PersonMilestoneQuery& query,
      int limit
  ) const;

  // Which milestone data the recovery snapshot must preserve on live cards.
  bool has_resolutions(const std::string& project_id) const;
  bool has_people(const std::string& project_id) const;

  // Legacy Calendar query: the `start` role as an instant in [from, to].
  std::vector<holder::model::Milestone> list_in_range(
      const std::string& project_id,
      long long from,
      long long to
  ) const;

  // Query one free-form role, or any role when it is nullopt. Day values and instants are
  // deliberately separate ranges. Both exclude milestones on trashed cards.
  std::vector<holder::model::Milestone> list_days_in_range(
      const std::string& project_id,
      const std::optional<std::string>& role,
      const std::string& from,
      const std::string& to
  ) const;
  std::vector<holder::model::Milestone> list_instants_in_range(
      const std::string& project_id,
      const std::optional<std::string>& role,
      long long from,
      long long to
  ) const;

 private:
  holder::platform::Db& db_;
};

} // namespace holder::card
