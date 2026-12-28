#pragma once

#include "model/Identity.h"

#include <map>
#include <set>
#include <string>
#include <vector>

struct holder_context;

namespace holder::contract {

// A recovery snapshot can contain forward references and cycles, including a
// person's preferred name pointing to a claim whose subject is that person.
class RecoveryPeople {
 public:
  using Ids = std::map<std::string, std::string>;
  void add(model::Identity person);
  void add(model::Claim claim);
  void require_person(const std::string& id);
  void validate(
      const std::set<std::string>& cards,
      const std::map<std::string, std::size_t>& resources
  ) const;
  const Ids& identity_ids() const { return identity_ids_; }
  void restore(
      holder_context& context,
      const std::string& project_id,
      const Ids& cards,
      const Ids& resources
  );

 private:
  Ids identity_ids_;
  Ids claim_ids_;
  std::set<std::string> required_people_;
  std::vector<model::Identity> people_;
  std::vector<model::Claim> claims_;
};

} // namespace holder::contract
