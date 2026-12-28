#include "api/RecoveryPeople.h"

#include "api/Contract.h"
#include "capi/Context.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"

#include <stdexcept>
#include <utility>

namespace holder::contract {
namespace {

// Historical references can outlive their targets. Give each absent target
// one ID in its own type's map, without inventing a record or looking up the
// old ID on this device. Only call this after reading all of that type's rows.
const std::string& reference_id(RecoveryPeople::Ids& ids, const std::string& old_id) {
  auto [it, inserted] = ids.try_emplace(old_id);
  if (inserted) it->second = identity::uuid_v7();
  return it->second;
}

} // namespace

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

void RecoveryPeople::note_person_link(const std::string& id) {
  // A hand-edited card can contain a typo. Leave it out of the ID map so
  // CardStore skips just that link, without guessing which person was meant.
  if (!identity::is_valid_uuid(id) || id.find_first_of("ABCDEF") != std::string::npos) return;
  linked_people_.insert(id);
}

void RecoveryPeople::prepare() {
  // CardStore resolves links before the claims are written. Both must use the
  // same ID even when the person's file is gone.
  for (const auto& id : linked_people_)
    reference_id(identity_ids_, id);

  // Check a preferred name or correction whenever its target is available.
  // A truncated snapshot may end before the claim that it references.
  std::map<std::string, const model::Claim*> by_id;
  for (const auto& claim : claims_)
    by_id.emplace(claim.claim_id, &claim);
  for (const auto& person : people_) {
    if (!person.preferred_name_claim_id) continue;
    const auto found = by_id.find(*person.preferred_name_claim_id);
    if (found == by_id.end()) continue;
    const auto& name = *found->second;
    if (name.subject != model::ClaimReference{"identity", person.identity_id} ||
        name.property != "known_as" || !std::holds_alternative<model::ClaimText>(name.value))
      throw InvalidArgument("invalid preferred name claim: " + name.claim_id);
  }
  for (const auto& claim : claims_) {
    if (!claim.corrects) continue;
    const auto found = by_id.find(*claim.corrects);
    if (found == by_id.end()) continue;
    const auto& original = *found->second;
    if (original.subject != claim.subject || original.property != claim.property)
      throw InvalidArgument("invalid claim correction: " + claim.claim_id);
  }
}

void RecoveryPeople::restore(
    holder_context& context,
    const std::string& project_id,
    Ids cards,
    Ids resources
) {
  if (people_.empty() && claims_.empty()) return;
  const auto remap = [&](model::ClaimReference& ref) {
    auto& ids = ref.object_type == "card"       ? cards
                : ref.object_type == "resource" ? resources
                : ref.object_type == "identity" ? identity_ids_
                                                : claim_ids_;
    ref.object_id = reference_id(ids, ref.object_id);
  };
  for (auto& person : people_) {
    person.project_id = project_id;
    person.identity_id = identity_ids_.at(person.identity_id);
    if (person.preferred_name_claim_id)
      person.preferred_name_claim_id = reference_id(claim_ids_, *person.preferred_name_claim_id);
  }
  for (auto& claim : claims_) {
    claim.project_id = project_id;
    claim.claim_id = claim_ids_.at(claim.claim_id);
    remap(claim.subject);
    if (claim.source) remap(*claim.source);
    if (claim.asserted_by) claim.asserted_by = reference_id(identity_ids_, *claim.asserted_by);
    if (auto relation = std::get_if<model::ClaimRelationship>(&claim.value))
      remap(relation->target);
    if (claim.corrects) claim.corrects = reference_id(claim_ids_, *claim.corrects);
  }
  try {
    identity::IdentityStore(context.db, context.git).restore(project_id, people_, claims_);
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
}

} // namespace holder::contract
