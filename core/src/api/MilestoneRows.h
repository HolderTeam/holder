#pragma once

#include "api/Contract.h"
#include "api/MilestonePeople.h"
#include "api/MilestoneResolution.h"
#include "model/Milestone.h"

namespace holder::contract {

inline Milestone to_milestone(const holder::model::Milestone& milestone) {
  Milestone out{
      milestone.milestone_id,
      milestone.project_id,
      milestone.card_id,
      {},
      milestone.kind,
      milestone.description,
      milestone.created_at,
      milestone.updated_at,
      milestone_people(milestone),
      milestone_resolution(milestone.outcome)
  };
  for (const auto& date : milestone.dates)
    out.dates.push_back({date.role, date.date, date.datetime});
  return out;
}

inline std::vector<Milestone> to_milestones(const std::vector<holder::model::Milestone>& milestones
) {
  std::vector<Milestone> out;
  out.reserve(milestones.size());
  for (const auto& milestone : milestones)
    out.push_back(to_milestone(milestone));
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.

} // namespace holder::contract
