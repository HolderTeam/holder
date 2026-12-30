#pragma once

#include "api/Contract.h"

namespace holder::contract {

inline MilestoneResolution milestone_resolution(const std::string& outcome) {
  if (outcome == "outstanding") return {MilestoneResolutionOutcome::Outstanding};
  if (outcome == "completed") return {MilestoneResolutionOutcome::Completed};
  if (outcome == "cancelled") return {MilestoneResolutionOutcome::Cancelled};
  if (outcome == "skipped") return {MilestoneResolutionOutcome::Skipped};
  throw InvalidArgument("unknown milestone outcome");
}

inline const char* milestone_outcome(const MilestoneResolution& resolution) {
  switch (resolution.outcome) {
  case MilestoneResolutionOutcome::Outstanding:
    return "outstanding";
  case MilestoneResolutionOutcome::Completed:
    return "completed";
  case MilestoneResolutionOutcome::Cancelled:
    return "cancelled";
  case MilestoneResolutionOutcome::Skipped:
    return "skipped";
  }
  throw InvalidArgument("unknown milestone outcome");
}

} // namespace holder::contract
