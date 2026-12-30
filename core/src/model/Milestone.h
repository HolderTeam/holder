#pragma once

#include "identity/Uuid.h"
#include "model/MilestoneDate.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace holder::model {

struct MilestonePerson {
  std::string identity_id;
  std::string role;
  bool operator==(const MilestonePerson&) const = default;
};

inline bool is_milestone_role(const std::string& role) {
  return role == "participant" || role == "responsible" || role == "promised_to";
}

inline bool is_milestone_outcome(const std::string& outcome) {
  return outcome == "outstanding" || outcome == "completed" || outcome == "cancelled" ||
         outcome == "skipped";
}

inline void validate_milestone_people(const std::vector<MilestonePerson>& people) {
  std::set<std::pair<std::string, std::string>> seen;
  for (const auto& person : people) {
    if (!is_milestone_role(person.role))
      throw std::invalid_argument("unknown milestone person role");
    if (!holder::identity::is_valid_uuid(person.identity_id) ||
        person.identity_id.find_first_of("ABCDEF") != std::string::npos)
      throw std::invalid_argument("invalid milestone identity ID");
    if (!seen.emplace(person.identity_id, person.role).second)
      throw std::invalid_argument("duplicate person and role on a milestone");
  }
}

inline void validate_milestone_outcome(const std::string& outcome) {
  if (!is_milestone_outcome(outcome)) throw std::invalid_argument("unknown milestone outcome");
}

struct Milestone {
  std::string milestone_id;
  std::string project_id;
  std::string card_id;
  std::vector<MilestoneDate> dates;
  std::optional<std::string> kind;
  std::optional<std::string> description;
  long long created_at = 0;
  long long updated_at = 0;
  std::vector<MilestonePerson> people{};
  // Unrecognised fields belong to the Git record. SQLite only projects the fields it knows. An
  // outcome, or people with a role, that only a newer version knows are among them.
  std::string other_fields_yaml{};
  // Only an explicit outcome closes a milestone, regardless of date roles.
  std::string outcome = "outstanding";
};

// Timestamp-only adapters can represent a role only when it has one value.
inline const MilestoneDate* milestone_unique_date_for_role(
    const Milestone& milestone,
    const std::string& role
) {
  const auto it =
      std::find_if(milestone.dates.begin(), milestone.dates.end(), [&](const auto& value) {
        return value.role == role;
      });
  if (it == milestone.dates.end()) return nullptr;
  return std::find_if(
             std::next(it),
             milestone.dates.end(),
             [&](const auto& value) {
               return value.role == role;
             }
         ) == milestone.dates.end()
             ? &*it
             : nullptr;
}

inline std::optional<long long> milestone_epoch_for_role(
    const Milestone& milestone,
    const std::string& role
) {
  const auto* value = milestone_unique_date_for_role(milestone, role);
  return value ? milestone_legacy_epoch(*value) : std::nullopt;
}

} // namespace holder::model
