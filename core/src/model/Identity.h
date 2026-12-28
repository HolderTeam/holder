#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace holder::model {

// A stored record could not be decoded. Invalid input to a new write remains an argument error.
struct IdentityRecordError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Project records corresponding to contract/interface/identities. All references are local
// to the owning project, even if the referred object is no longer present.
struct Identity {
  std::string project_id;
  std::string identity_id;
  std::int64_t created_at = 0;
  std::optional<std::string> preferred_name_claim_id;
  bool operator==(const Identity&) const = default;
};

struct ClaimReference {
  std::string object_type;
  std::string object_id;
  bool operator==(const ClaimReference&) const = default;
};

struct ClaimText {
  std::string text;
  bool operator==(const ClaimText&) const = default;
};

struct ClaimAccount {
  std::string service;
  std::string host;
  std::string identifier_type;
  std::string identifier;
  bool operator==(const ClaimAccount&) const = default;
};

struct ClaimRelationship {
  ClaimReference target;
  bool operator==(const ClaimRelationship&) const = default;
};

struct ClaimFrom {
  std::int64_t valid_from = 0;
  std::optional<std::int64_t> duration_seconds;
  bool operator==(const ClaimFrom&) const = default;
};

struct ClaimUntil {
  std::int64_t valid_until = 0;
  bool operator==(const ClaimUntil&) const = default;
};

struct Claim {
  std::string project_id;
  std::string claim_id;
  ClaimReference subject;
  std::string property;
  std::variant<ClaimText, ClaimAccount, ClaimRelationship> value;
  std::optional<std::variant<ClaimFrom, ClaimUntil>> validity;
  std::int64_t recorded_at = 0;
  std::optional<std::string> asserted_by;
  std::optional<ClaimReference> source;
  std::optional<std::string> corrects;
  bool withdrawn = false;
  bool operator==(const Claim&) const = default;
};

} // namespace holder::model
