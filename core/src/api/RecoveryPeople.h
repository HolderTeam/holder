#pragma once

#include "model/Identity.h"

#include <map>
#include <set>
#include <string>
#include <vector>

struct holder_context;

namespace holder::contract {

// Whether something restored can have this ID, rather than a new one: only a proper one, in the
// form that Holder makes.
bool can_be_kept(const std::string& id);

// A recovery snapshot can contain forward references and cycles, including a
// person's preferred name pointing to a claim whose subject is that person.
class RecoveryPeople {
 public:
  using Ids = std::map<std::string, std::string>;
  // With [keep_ids], everything keeps the ID it has in the snapshot.
  explicit RecoveryPeople(bool keep_ids = false)
      : keep_ids_(keep_ids) {}
  void add(model::Identity person);
  void add(model::Claim claim);
  void note_person_link(const std::string& id);
  void prepare();
  const Ids& identity_ids() const { return identity_ids_; }
  void restore(holder_context& context, const std::string& project_id, Ids cards, Ids resources);

  // Leaves out what the project has already.
  void leave_out_known(holder_context& context, const std::string& project_id);

 private:
  std::string new_id(const std::string& old_id) const;
  const std::string& reference_id(Ids& ids, const std::string& old_id) const;

  bool keep_ids_;
  Ids identity_ids_;
  Ids claim_ids_;
  std::set<std::string> linked_people_;
  std::vector<model::Identity> people_;
  std::vector<model::Claim> claims_;
};

} // namespace holder::contract
