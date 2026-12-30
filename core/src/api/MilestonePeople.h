#pragma once

#include "api/Contract.h"
#include "model/Milestone.h"

namespace holder::contract {

inline MilestonePersonRole milestone_person_role(const std::string& role) {
  if (role == "participant") return MilestonePersonRole::Participant;
  if (role == "responsible") return MilestonePersonRole::Responsible;
  if (role == "promised_to") return MilestonePersonRole::PromisedTo;
  throw InvalidArgument("unknown milestone person role");
}

inline const char* milestone_role_name(MilestonePersonRole role) {
  switch (role) {
  case MilestonePersonRole::Participant:
    return "participant";
  case MilestonePersonRole::Responsible:
    return "responsible";
  case MilestonePersonRole::PromisedTo:
    return "promised_to";
  }
  throw InvalidArgument("unknown milestone person role");
}

inline std::vector<MilestonePerson> milestone_people(const model::Milestone& milestone) {
  std::vector<MilestonePerson> result;
  for (const auto& person : milestone.people)
    result.push_back({person.identity_id, milestone_person_role(person.role)});
  return result;
}

inline std::vector<model::MilestonePerson> to_people(const std::vector<MilestonePerson>& people) {
  std::vector<model::MilestonePerson> result;
  for (const auto& person : people)
    result.push_back({person.identity_id, milestone_role_name(person.role)});
  try {
    model::validate_milestone_people(result);
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
  return result;
}

} // namespace holder::contract
