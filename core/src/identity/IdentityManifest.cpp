#include "identity/IdentityManifest.h"

#include "identity/Uuid.h"
#include "platform/PathText.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <limits>
#include <set>
#include <stdexcept>
#include <vector>

namespace holder::identity {
namespace {
using Json = nlohmann::json;
using namespace holder::model;

void require(bool valid) {
  if (!valid) throw std::invalid_argument("invalid identity or claim record");
}

bool canonical_id(const std::string& id) {
  return is_valid_uuid(id) && id.find_first_of("ABCDEF") == std::string::npos;
}

std::string record_path(const std::string& directory, const std::string& id) {
  require(canonical_id(id));
  return directory + "/" + id.substr(0, 2) + "/" + id.substr(2, 2) + "/" + id + ".json";
}

void validate(const Identity& person) {
  require(!person.project_id.empty() && canonical_id(person.identity_id));
  if (person.preferred_name_claim_id) require(canonical_id(*person.preferred_name_claim_id));
}

void validate(const ClaimReference& ref) {
  if (ref.object_type == "identity" || ref.object_type == "claim") {
    require(canonical_id(ref.object_id));
  } else {
    require((ref.object_type == "card" || ref.object_type == "resource") && !ref.object_id.empty());
  }
}

void validate(const Claim& claim) {
  require(!claim.project_id.empty() && canonical_id(claim.claim_id) && !claim.property.empty());
  validate(claim.subject);
  if (claim.source) validate(*claim.source);
  if (claim.asserted_by) require(canonical_id(*claim.asserted_by));
  if (claim.corrects) require(canonical_id(*claim.corrects) && *claim.corrects != claim.claim_id);
  if (const auto* text = std::get_if<ClaimText>(&claim.value)) {
    require(!text->text.empty());
  } else if (const auto* account = std::get_if<ClaimAccount>(&claim.value)) {
    require(!account->service.empty() && !account->host.empty() && !account->identifier.empty());
    require(account->identifier_type == "id" || account->identifier_type == "login");
  } else {
    validate(std::get<ClaimRelationship>(claim.value).target);
  }
  if (claim.validity) {
    const auto* from = std::get_if<ClaimFrom>(&*claim.validity);
    if (from && from->duration_seconds) {
      const auto duration = *from->duration_seconds;
      if (duration <= 0 || from->valid_from > std::numeric_limits<std::int64_t>::max() - duration)
        throw std::invalid_argument("invalid claim duration or unrepresentable exclusive end");
    }
  }
}

Json reference(const ClaimReference& ref) {
  return {{"object_type", ref.object_type}, {"object_id", ref.object_id}};
}

template <typename T> Json nullable(const std::optional<T>& value) {
  return value ? Json(*value) : Json(nullptr);
}

Json claim_value(const Claim& claim) {
  if (const auto* text = std::get_if<ClaimText>(&claim.value))
    return {{"kind", "text"}, {"text", text->text}};
  if (const auto* account = std::get_if<ClaimAccount>(&claim.value))
    return {
        {"kind", "account"},
        {"service", account->service},
        {"host", account->host},
        {"identifier_type", account->identifier_type},
        {"identifier", account->identifier}
    };
  return {
      {"kind", "reference"},
      {"target", reference(std::get<ClaimRelationship>(claim.value).target)}
  };
}

Json validity(const Claim& claim) {
  if (!claim.validity) return nullptr;
  if (const auto* from = std::get_if<ClaimFrom>(&*claim.validity))
    return {
        {"kind", "from"},
        {"valid_from", from->valid_from},
        {"duration_seconds", nullable(from->duration_seconds)}
    };
  return {{"kind", "until"}, {"valid_until", std::get<ClaimUntil>(*claim.validity).valid_until}};
}

// Reject duplicate keys and embedded NULs (which the parser treats as end of input).
// Parser diagnostics can contain the input, so never forward them to a rebuild log.
Json read_record(const std::string& bytes) {
  require(bytes.find('\0') == std::string::npos);
  std::vector<std::set<std::string>> keys;
  auto check_keys = [&](int depth, Json::parse_event_t event, const Json& value) {
    require(depth <= 4);
    if (event == Json::parse_event_t::object_start) keys.emplace_back();
    if (event == Json::parse_event_t::key)
      require(keys.back().insert(value.get<std::string>()).second);
    if (event == Json::parse_event_t::object_end) keys.pop_back();
    return true;
  };
  const auto body = Json::parse(bytes, check_keys, false);
  require(body.is_object());
  if (!body.contains("version") || !body["version"].is_number_integer() || body["version"] != 1)
    throw std::invalid_argument("unsupported identity or claim record version");
  return body;
}

std::int64_t seconds(const Json& field) {
  require(field.is_number_integer());
  if (field.is_number_unsigned())
    require(field.get<std::uint64_t>() <= std::numeric_limits<std::int64_t>::max());
  return field.get<std::int64_t>();
}

std::optional<std::string> optional_id(const Json& field) {
  if (field.is_null()) return std::nullopt;
  return field.get<std::string>();
}

ClaimReference read_reference(const Json& ref) {
  require(ref.size() == 2);
  return {ref.at("object_type").get<std::string>(), ref.at("object_id").get<std::string>()};
}

} // namespace

std::string identity_rel_path(const std::string& id) { return record_path("identities", id); }
std::string claim_rel_path(const std::string& id) { return record_path("claims", id); }

bool is_identity_record_path(const std::string& path) {
  const auto id = path_to_utf8(path_from_utf8(path).stem());
  return canonical_id(id) && (path == identity_rel_path(id) || path == claim_rel_path(id));
}

std::string render_identity(const Identity& person) {
  validate(person);
  const Json body = {
      {"version", 1},
      {"project_id", person.project_id},
      {"identity_id", person.identity_id},
      {"created_at", person.created_at},
      {"preferred_name_claim_id", nullable(person.preferred_name_claim_id)}
  };
  return body.dump(2) + "\n";
}

std::string render_claim(const Claim& claim) {
  validate(claim);
  const Json body = {
      {"version", 1},
      {"project_id", claim.project_id},
      {"claim_id", claim.claim_id},
      {"subject", reference(claim.subject)},
      {"property", claim.property},
      {"value", claim_value(claim)},
      {"validity", validity(claim)},
      {"recorded_at", claim.recorded_at},
      {"asserted_by", nullable(claim.asserted_by)},
      {"source", claim.source ? reference(*claim.source) : Json(nullptr)},
      {"corrects", nullable(claim.corrects)},
      {"withdrawn", claim.withdrawn}
  };
  return body.dump(2) + "\n";
}

Identity parse_identity(const std::string& bytes) try {
  const auto body = read_record(bytes);
  require(body.size() == 5);
  Identity person{
      body.at("project_id").get<std::string>(),
      body.at("identity_id").get<std::string>(),
      seconds(body.at("created_at")),
      optional_id(body.at("preferred_name_claim_id"))
  };
  validate(person);
  return person;
} catch (const Json::exception&) {
  throw std::invalid_argument("invalid identity record");
}

Claim parse_claim(const std::string& bytes) try {
  const auto body = read_record(bytes);
  require(body.size() == 12);
  Claim claim;
  claim.project_id = body.at("project_id").get<std::string>();
  claim.claim_id = body.at("claim_id").get<std::string>();
  claim.subject = read_reference(body.at("subject"));
  claim.property = body.at("property").get<std::string>();
  const auto& value = body.at("value");
  const auto& kind = value.at("kind");
  if (kind == "text") {
    require(value.size() == 2);
    claim.value = ClaimText{value.at("text").get<std::string>()};
  } else if (kind == "account") {
    require(value.size() == 5);
    claim.value = ClaimAccount{
        value.at("service").get<std::string>(),
        value.at("host").get<std::string>(),
        value.at("identifier_type").get<std::string>(),
        value.at("identifier").get<std::string>()
    };
  } else {
    require(kind == "reference" && value.size() == 2);
    claim.value = ClaimRelationship{read_reference(value.at("target"))};
  }
  const auto& period = body.at("validity");
  if (!period.is_null()) {
    if (period.at("kind") == "from") {
      require(period.size() == 3);
      ClaimFrom from{seconds(period.at("valid_from")), std::nullopt};
      const auto& duration = period.at("duration_seconds");
      if (!duration.is_null()) from.duration_seconds = seconds(duration);
      claim.validity = from;
    } else {
      require(period.at("kind") == "until" && period.size() == 2);
      claim.validity = ClaimUntil{seconds(period.at("valid_until"))};
    }
  }
  claim.recorded_at = seconds(body.at("recorded_at"));
  claim.asserted_by = optional_id(body.at("asserted_by"));
  if (!body.at("source").is_null()) claim.source = read_reference(body.at("source"));
  claim.corrects = optional_id(body.at("corrects"));
  claim.withdrawn = body.at("withdrawn").get<bool>();
  validate(claim);
  return claim;
} catch (const Json::exception&) {
  throw std::invalid_argument("invalid claim record");
}

} // namespace holder::identity
