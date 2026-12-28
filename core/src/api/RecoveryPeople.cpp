#include "api/RecoveryPeople.h"

#include "api/Contract.h"
#include "capi/Context.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"

#include <stdexcept>
#include <utility>

namespace holder::contract {

void RecoveryPeople::add(model::Identity person) {
  if (!identity_ids_.emplace(person.identity_id, identity::uuid_v7()).second)
    throw InvalidArgument("duplicate identity in recovery snapshot: " + person.identity_id);
  people_.push_back(std::move(person));
}

void RecoveryPeople::add(model::Claim claim) {
  if (!claim_ids_.emplace(claim.claim_id, identity::uuid_v7()).second)
    throw InvalidArgument("duplicate claim in recovery snapshot: " + claim.claim_id);
  claims_.push_back(std::move(claim));
}

void RecoveryPeople::require_person(const std::string& id) { required_people_.insert(id); }

void RecoveryPeople::validate(
    const std::set<std::string>& cards,
    const std::map<std::string, std::size_t>& resources
) const {
  // Resolve against this snapshot alone. Even an exact ID match elsewhere on
  // the device must not repair a broken reference or expose another project.
  const auto require = [&](const model::ClaimReference& ref) {
    const auto& id = ref.object_id;
    if ((ref.object_type == "card" && cards.contains(id)) ||
        (ref.object_type == "resource" && resources.contains(id)) ||
        (ref.object_type == "identity" && identity_ids_.contains(id)) ||
        (ref.object_type == "claim" && claim_ids_.contains(id)))
      return;
    throw InvalidArgument("recovery snapshot is missing " + ref.object_type + ": " + id);
  };
  for (const auto& id : required_people_)
    require({"identity", id});
  std::map<std::string, const model::Claim*> by_id;
  for (const auto& claim : claims_)
    by_id.emplace(claim.claim_id, &claim);
  for (const auto& person : people_) {
    if (!person.preferred_name_claim_id) continue;
    require({"claim", *person.preferred_name_claim_id});
    const auto& name = *by_id.at(*person.preferred_name_claim_id);
    if (name.subject != model::ClaimReference{"identity", person.identity_id} ||
        name.property != "known_as" || !std::holds_alternative<model::ClaimText>(name.value))
      throw InvalidArgument("invalid preferred name claim: " + name.claim_id);
  }
  for (const auto& claim : claims_) {
    require(claim.subject);
    if (claim.source) require(*claim.source);
    if (claim.asserted_by) require({"identity", *claim.asserted_by});
    if (auto relation = std::get_if<model::ClaimRelationship>(&claim.value))
      require(relation->target);
    if (claim.corrects) {
      require({"claim", *claim.corrects});
      const auto& original = *by_id.at(*claim.corrects);
      if (original.subject != claim.subject || original.property != claim.property ||
          original.claim_id == claim.claim_id)
        throw InvalidArgument("invalid claim correction: " + claim.claim_id);
    }
  }
}

void RecoveryPeople::restore(
    holder_context& context,
    const std::string& project_id,
    const Ids& cards,
    const Ids& resources
) {
  if (people_.empty() && claims_.empty()) return;
  const auto remap = [&](model::ClaimReference& ref) {
    const auto& ids = ref.object_type == "card"       ? cards
                      : ref.object_type == "resource" ? resources
                      : ref.object_type == "identity" ? identity_ids_
                                                      : claim_ids_;
    ref.object_id = ids.at(ref.object_id);
  };
  for (auto& person : people_) {
    person.project_id = project_id;
    person.identity_id = identity_ids_.at(person.identity_id);
    if (person.preferred_name_claim_id)
      person.preferred_name_claim_id = claim_ids_.at(*person.preferred_name_claim_id);
  }
  for (auto& claim : claims_) {
    claim.project_id = project_id;
    claim.claim_id = claim_ids_.at(claim.claim_id);
    remap(claim.subject);
    if (claim.source) remap(*claim.source);
    if (claim.asserted_by) claim.asserted_by = identity_ids_.at(*claim.asserted_by);
    if (auto relation = std::get_if<model::ClaimRelationship>(&claim.value))
      remap(relation->target);
    if (claim.corrects) claim.corrects = claim_ids_.at(*claim.corrects);
  }
  try {
    identity::IdentityStore(context.db, context.git).restore(project_id, people_, claims_);
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
}

} // namespace holder::contract
