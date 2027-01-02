// Recovery snapshots from contract/interface/recovery/snapshot.py: a project's live cards, read a
// page at a time as records and as lines in core's encoding, and restored from those lines into a
// new project.
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CardCursor.h"
#include "api/CoreErrors.h"
#include "api/MilestonePeople.h"
#include "api/MilestoneResolution.h"
#include "api/RecoveryPeople.h"
#include "api/RecoverySnapshots.h"

#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "card/LinkRepo.h"
#include "card/MilestoneRepo.h"
#include "card/TagExtractor.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "home/Home.h"
#include "home/MergeHome.h"
#include "home/UseHome.h"
#include "identity/IdentityManifest.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "model/MilestoneDate.h"
#include "platform/Tx.h"
#include "project/DefaultProject.h"
#include "project/ProjectRepo.h"
#include "project/RestoredBackups.h"
#include "resource/LocalDirectoryProvider.h"
#include "resource/LocationRepo.h"
#include "resource/LocationStore.h"
#include "resource/ResourceRepo.h"
#include "resource/ResourceStore.h"

#include <git2.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <climits>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace holder::contract {
namespace {

using nlohmann::json;

std::filesystem::path utf8_path(const std::string& path) {
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

// Use the oldest format that can carry all the data. Mark every line so a
// reader that cannot preserve milestone roles, outcomes or card types rejects the snapshot.
constexpr const char* FORMAT = "holder-recovery-snapshot";
constexpr int CARDS_ONLY = 1;
constexpr int WITH_PEOPLE = 2;
constexpr int WITH_MILESTONE_PEOPLE = 3;
constexpr int WITH_MILESTONE_OUTCOMES = 4;
constexpr int WITH_CARD_TYPES = 5;

int snapshot_version(holder_context& context, const std::string& project_id, bool has_people) {
  if (card::CardRepo(context.db).has_types(project_id)) return WITH_CARD_TYPES;
  card::MilestoneRepo milestones(context.db);
  if (milestones.has_resolutions(project_id)) return WITH_MILESTONE_OUTCOMES;
  if (milestones.has_people(project_id)) return WITH_MILESTONE_PEOPLE;
  return has_people ? WITH_PEOPLE : CARDS_ONLY;
}

struct Declarations {
  std::vector<RecoverySnapshotResource> resources;
  std::vector<RecoverySnapshotLocation> locations;
};

// -- Choices of literals, as the contract spells them --

const char* name(RecoverySnapshotLinkTargetType value) {
  switch (value) {
  case RecoverySnapshotLinkTargetType::Card:
    return "card";
  case RecoverySnapshotLinkTargetType::AiMessage:
    return "ai_message";
  case RecoverySnapshotLinkTargetType::AiThread:
    return "ai_thread";
  case RecoverySnapshotLinkTargetType::Resource:
    return "resource";
  case RecoverySnapshotLinkTargetType::Identity:
    return "identity";
  }
  throw Error("unknown link target type"
  ); // LCOV_EXCL_LINE - private serializer handles every validated enum value.
}

RecoverySnapshotLinkTargetType link_target_type(const std::string& value) {
  if (value == "card") return RecoverySnapshotLinkTargetType::Card;
  if (value == "ai_message") return RecoverySnapshotLinkTargetType::AiMessage;
  if (value == "ai_thread") return RecoverySnapshotLinkTargetType::AiThread;
  if (value == "resource") return RecoverySnapshotLinkTargetType::Resource;
  if (value == "identity") return RecoverySnapshotLinkTargetType::Identity;
  throw InvalidArgument("unknown link target type: " + value);
}

const char* name(RecoverySnapshotPlacementEncoding value) {
  switch (value) {
  case RecoverySnapshotPlacementEncoding::Plain:
    return "plain";
  case RecoverySnapshotPlacementEncoding::HolderAssetV1:
    return "holder_asset_v1";
  }
  throw Error("unknown placement encoding"
  ); // LCOV_EXCL_LINE - private serializer handles every validated enum value.
}

RecoverySnapshotPlacementEncoding placement_encoding(const std::string& value) {
  if (value == "plain") return RecoverySnapshotPlacementEncoding::Plain;
  if (value == "holder_asset_v1") return RecoverySnapshotPlacementEncoding::HolderAssetV1;
  throw InvalidArgument("unknown placement encoding: " + value);
}

const char* name(RecoverySnapshotLocationProvider value) {
  switch (value) {
  case RecoverySnapshotLocationProvider::LocalDirectory:
    return "local_directory";
  case RecoverySnapshotLocationProvider::S3Compatible:
    return "s3_compatible";
  case RecoverySnapshotLocationProvider::GoogleDrive:
    return "google-drive";
  }
  throw Error("unknown storage provider"
  ); // LCOV_EXCL_LINE - private serializer handles every validated enum value.
}

RecoverySnapshotLocationProvider location_provider(const std::string& value) {
  if (value == "local_directory") return RecoverySnapshotLocationProvider::LocalDirectory;
  if (value == "s3_compatible") return RecoverySnapshotLocationProvider::S3Compatible;
  if (value == "google-drive") return RecoverySnapshotLocationProvider::GoogleDrive;
  throw InvalidArgument("unknown storage provider: " + value);
}

const char* name(RecoverySnapshotCardPrivacyMode value) {
  switch (value) {
  case RecoverySnapshotCardPrivacyMode::EncryptedGit:
    return "encrypted_git";
  case RecoverySnapshotCardPrivacyMode::Plain:
    return "plain";
  }
  throw Error("unknown privacy mode"
  ); // LCOV_EXCL_LINE - private serializer handles every validated enum value.
}

RecoverySnapshotCardPrivacyMode card_privacy_mode(const std::string& value) {
  if (value == "encrypted_git") return RecoverySnapshotCardPrivacyMode::EncryptedGit;
  if (value == "plain") return RecoverySnapshotCardPrivacyMode::Plain;
  throw InvalidArgument("unknown privacy mode: " + value);
}

// -- Core's records as the snapshot's --

RecoverySnapshotLocation to_snapshot(const holder::model::Location& location) {
  RecoverySnapshotLocation out;
  out.location_id = location.location_id;
  out.name = location.name;
  // A provider the contract does not name is core's own data gone wrong, not the caller's.
  try {
    out.provider = location_provider(location.provider);
  } catch (const InvalidArgument& error) {
    throw Error(error.what());
  }
  out.configuration = location.configuration;
  out.created_at = location.created_at;
  out.updated_at = location.updated_at;
  return out;
}

RecoverySnapshotResource to_snapshot(const holder::model::ResourceBundle& bundle) {
  RecoverySnapshotResource out;
  out.resource_id = bundle.resource.resource_id;
  out.type = bundle.resource.type;
  out.label = bundle.resource.label;
  out.metadata = bundle.resource.metadata;
  out.created_at = bundle.resource.created_at;
  out.updated_at = bundle.resource.updated_at;
  for (const auto& asset : bundle.assets) {
    RecoverySnapshotAsset item;
    item.asset_id = asset.asset_id;
    item.original_filename = asset.original_filename;
    item.media_type = asset.media_type;
    item.byte_size = asset.byte_size;
    item.plaintext_sha256 = asset.plaintext_sha256;
    item.created_at = asset.created_at;
    item.updated_at = asset.updated_at;
    for (const auto& placement : asset.placements) {
      RecoverySnapshotPlacement stored;
      stored.placement_id = placement.placement_id;
      stored.location_id = placement.location_id;
      stored.object_key = placement.object_key;
      try {
        stored.encoding = placement_encoding(placement.encoding);
      } catch (const InvalidArgument& error) {
        throw Error(error.what());
      }
      stored.stored_byte_size = placement.stored_byte_size;
      stored.stored_sha256 = placement.stored_sha256;
      stored.created_at = placement.created_at;
      item.placements.push_back(std::move(stored));
    }
    out.assets.push_back(std::move(item));
  }
  return out;
}

// Claims can be the only references to a resource. Use the same portable
// declarations as a card link, never a device binding or storage credential.
void include_resources(
    holder_context& context,
    const std::string& project_id,
    const std::set<std::string>& ids,
    auto& out
) {
  holder::resource::ResourceRepo resources(context.db);
  holder::resource::LocationRepo locations(context.db);
  std::set<std::string> included_locations;
  for (const auto& id : ids) {
    const auto bundle = resources.get_bundle(id);
    if (!bundle || bundle->resource.project_id != project_id) continue;
    out.resources.push_back(to_snapshot(*bundle));
    for (const auto& asset : bundle->assets) {
      for (const auto& placement : asset.placements) {
        if (!included_locations.insert(placement.location_id).second) continue;
        if (const auto location = locations.get(placement.location_id);
            location && location->project_id == project_id)
          out.locations.push_back(to_snapshot(*location));
      }
    }
  }
}

RecoverySnapshotCard to_snapshot(
    holder_context& context,
    const holder::model::Project& project,
    const holder::model::Card& card,
    holder::card::CardText text,
    int version
) {
  RecoverySnapshotCard out;
  out.card_id = card.card_id;
  out.project_id = project.project_id;
  out.project_name = project.name;
  try {
    out.privacy_mode = card_privacy_mode(project.privacy_mode);
  } catch (const InvalidArgument& error) {
    throw Error(error.what());
  }
  out.title = text.title.empty() ? card.title : text.title;
  out.written_by_ai = text.written_by_ai;
  out.content = std::move(text.content);
  out.tags = std::move(text.tags);
  if (version < WITH_CARD_TYPES) {
    if (text.card_type)
      throw InvalidArgument("a card's type changed during backup, restart the snapshot");
    // Somebody added this to the file by hand. Without a type it isn't an AI card, and it mustn't
    // stop the backup.
    text.prompted.reset();
  }
  out.card_type = std::move(text.card_type);
  out.prompted = std::move(text.prompted);
  out.parent_card_id = card.parent_card_id;
  out.sort_key = card.sort_key;
  out.created_at = card.created_at;
  out.updated_at = card.updated_at;

  std::set<std::string> included_resources;
  for (const auto& link :
       holder::card::LinkRepo(context.db).list_outgoing(project.project_id, card.card_id)) {
    RecoverySnapshotLink item;
    try {
      item.target_type = link_target_type(link.to_type);
    } catch (const InvalidArgument& error) {
      throw Error(error.what());
    }
    item.target_id = link.to_card_id;
    item.target_project_id = link.target_project_id;
    item.kind = link.kind;
    item.label = link.label;
    out.links.push_back(std::move(item));
    if (link.to_type == "resource") included_resources.insert(link.to_card_id);
  }
  include_resources(context, project.project_id, included_resources, out);
  for (const auto& milestone :
       holder::card::MilestoneRepo(context.db).list_for_card(project.project_id, card.card_id)) {
    RecoverySnapshotMilestone item;
    for (const auto& date : milestone.dates)
      item.dates.push_back({date.role, date.date, date.datetime});
    item.kind = milestone.kind;
    item.description = milestone.description;
    item.resolution = milestone_resolution(milestone.outcome);
    if (version < WITH_MILESTONE_OUTCOMES && milestone.outcome != "outstanding")
      throw InvalidArgument("milestone outcome changed during backup, restart the snapshot");
    if (version >= WITH_MILESTONE_PEOPLE) item.people = milestone_people(milestone);
    out.milestones.push_back(std::move(item));
  }
  return out;
}

// -- The snapshot's records as JSON --

json optional(const std::optional<std::string>& value) {
  return value ? json(*value) : json(nullptr);
}

json declarations_json(const auto& card) {
  json resources = json::array();
  for (const auto& resource : card.resources) {
    json assets = json::array();
    for (const auto& asset : resource.assets) {
      json placements = json::array();
      for (const auto& placement : asset.placements) {
        placements.push_back(
            {{"placement_id", placement.placement_id},
             {"location_id", placement.location_id},
             {"object_key", placement.object_key},
             {"encoding", name(placement.encoding)}, // LCOV_EXCL_LINE - GCC cleanup-only counter
             {"stored_byte_size", placement.stored_byte_size},
             {"stored_sha256", placement.stored_sha256},
             {"created_at", placement.created_at}}
        );
      }
      assets.push_back(
          {{"asset_id", asset.asset_id},
           {"original_filename", asset.original_filename},
           {"media_type", asset.media_type},
           {"byte_size", asset.byte_size},
           {"plaintext_sha256", asset.plaintext_sha256},
           {"placements", std::move(placements)},
           {"created_at", asset.created_at},
           {"updated_at", asset.updated_at}}
      );
    } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
    resources.push_back(
        {{"resource_id", resource.resource_id},
         {"type", resource.type},
         {"label", resource.label},
         {"metadata", resource.metadata},
         {"assets", std::move(assets)},
         {"created_at", resource.created_at},
         {"updated_at", resource.updated_at}}
    );
  } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
  json locations = json::array();
  for (const auto& location : card.locations) {
    locations.push_back(
        {{"location_id", location.location_id},
         {"name", location.name},
         {"provider", name(location.provider)}, // LCOV_EXCL_LINE - GCC cleanup-only counter; normal
                                                // expression is measured on adjacent lines.
         {"configuration", location.configuration},
         {"created_at", location.created_at},
         {"updated_at", location.updated_at}}
    );
  }
  return {{"resources", std::move(resources)}, {"locations", std::move(locations)}};
}

json to_json(const RecoverySnapshotCard& card, int version) {
  json links = json::array();
  for (const auto& link : card.links) {
    json item = {
        {"target_type", name(link.target_type)}, // LCOV_EXCL_LINE - GCC cleanup-only counter;
                                                 // normal expression is measured on adjacent lines.
        {"target_id", link.target_id},
        {"kind", link.kind},
        {"label", optional(link.label)}
    };
    if (link.target_project_id) item["target_project_id"] = *link.target_project_id;
    links.push_back(std::move(item));
  }
  json milestones = json::array();
  for (const auto& milestone : card.milestones) {
    json dates = json::array();
    for (const auto& date : milestone.dates) {
      json item = {{"role", date.role}};
      if (date.date) item["date"] = *date.date;
      if (date.datetime) item["datetime"] = *date.datetime;
      dates.push_back(std::move(item));
    }
    milestones.push_back(
        {{"dates", std::move(dates)},
         {"kind", optional(milestone.kind)},
         {"description", optional(milestone.description)}}
    );
    if (version >= WITH_MILESTONE_OUTCOMES)
      milestones.back()["outcome"] = milestone_outcome(milestone.resolution);
    if (version >= WITH_MILESTONE_PEOPLE) {
      auto& people = milestones.back()["people"] = json::array();
      for (const auto& person : milestone.people)
        people.push_back(
            {{"identity_id", person.identity_id}, {"role", milestone_role_name(person.role)}}
        );
    }
  } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
  auto result = declarations_json(card);
  result.update(
      {{"card_id", card.card_id},
       {"project_id", card.project_id},
       {"project_name", card.project_name},
       {"privacy_mode", name(card.privacy_mode)
       }, // LCOV_EXCL_LINE - GCC cleanup-only counter;
          // normal expression is measured on adjacent lines.
       {"title", card.title},
       {"content", card.content},
       {"tags", card.tags},
       {"parent_card_id", optional(card.parent_card_id)},
       {"sort_key", card.sort_key},
       {"created_at", card.created_at},
       {"updated_at", card.updated_at},
       {"links", std::move(links)},
       {"milestones", std::move(milestones)}}
  );
  // Old snapshots have no attribution. Keep ordinary card lines unchanged.
  if (card.written_by_ai) result["written_by_ai"] = true;
  if (version >= WITH_CARD_TYPES) {
    result["card_type"] = optional(card.card_type);
    auto& prompted = result["prompted"] = nullptr;
    if (card.prompted)
      prompted = {
          {"prompt", card.prompted->prompt},
          {"provider", optional(card.prompted->provider)},
          {"model", optional(card.prompted->model)},
          {"outcome", optional(card.prompted->outcome)},
          {"failure", optional(card.prompted->failure)},
          {"proposal", optional(card.prompted->proposal)}
      };
  }
  return result;
}

std::string encode_line(const RecoverySnapshotCard& card, int version) {
  return json{{"format", FORMAT}, {"version", version}, {"card", to_json(card, version)}}.dump();
}

using RecoveryRecord = holder::identity::IdentityStore::RecoveryRecord;
std::string record_key(const RecoveryRecord& record) {
  if (const auto* person = std::get_if<model::Identity>(&record))
    return "identity/" + person->identity_id;
  return "claim/" + std::get<model::Claim>(record).claim_id;
}

std::string encode_record(
    holder_context& context,
    const std::string& project,
    const RecoveryRecord& record,
    int version
) {
  json line = {{"format", FORMAT}, {"version", version}};
  if (const auto* person = std::get_if<model::Identity>(&record)) {
    if (person->project_id != project) throw DataCorrupted("foreign identity in project index");
    line["identity"] = json::parse(identity::render_identity(*person));
  } else {
    const auto& claim = std::get<model::Claim>(record);
    if (claim.project_id != project) throw DataCorrupted("foreign claim in project index");
    std::set<std::string> resources;
    const auto include = [&](const auto& ref) {
      if (ref.object_type == "resource") resources.insert(ref.object_id);
    };
    include(claim.subject);
    if (claim.source) include(*claim.source);
    if (auto relation = std::get_if<model::ClaimRelationship>(&claim.value))
      include(relation->target);
    Declarations evidence;
    include_resources(context, project, resources, evidence);
    line.update(declarations_json(evidence));
    line["claim"] = json::parse(identity::render_claim(claim));
  }
  return line.dump();
}

const json& field(const json& object, const char* key) {
  if (!object.is_object()) throw InvalidArgument(std::string("expected an object holding ") + key);
  const auto found = object.find(key);
  if (found == object.end()) throw InvalidArgument(std::string("missing field: ") + key);
  return *found;
}

std::string text(const json& object, const char* key, bool non_empty = false) {
  const auto& value = field(object, key);
  if (!value.is_string()) throw InvalidArgument(std::string("expected a string: ") + key);
  auto out = value.get<std::string>();
  if (non_empty && out.empty()) throw InvalidArgument(std::string("must not be empty: ") + key);
  return out;
}

std::optional<std::string> nullable_text(const json& object, const char* key) {
  if (field(object, key).is_null()) return std::nullopt;
  return text(object, key);
}

long long integer(const json& object, const char* key) {
  const auto& value = field(object, key);
  if (!value.is_number_integer() ||
      (value.is_number_unsigned() && value.get<unsigned long long>() > LLONG_MAX))
    throw InvalidArgument(std::string("expected an integer: ") + key);
  return value.get<long long>();
}

double number(const json& object, const char* key) {
  const auto& value = field(object, key);
  if (!value.is_number()) throw InvalidArgument(std::string("expected a number: ") + key);
  return value.get<double>();
}

const json& array(const json& object, const char* key) {
  const auto& value = field(object, key);
  if (!value.is_array()) throw InvalidArgument(std::string("expected an array: ") + key);
  return value;
}

std::map<std::string, std::string> string_map(const json& object, const char* key) {
  const auto& value = field(object, key);
  if (!value.is_object()) throw InvalidArgument(std::string("expected an object: ") + key);
  std::map<std::string, std::string> out;
  for (const auto& [entry, item] : value.items()) {
    if (!item.is_string()) throw InvalidArgument(std::string("expected strings in ") + key);
    out.emplace(entry, item.get<std::string>());
  }
  return out;
}

std::map<std::string, std::vector<std::string>> string_list_map(
    const json& object,
    const char* key
) {
  const auto& value = field(object, key);
  if (!value.is_object()) throw InvalidArgument(std::string("expected an object: ") + key);
  std::map<std::string, std::vector<std::string>> out;
  for (const auto& [entry, items] : value.items()) {
    if (!items.is_array())
      throw InvalidArgument(std::string("expected lists of strings in ") + key);
    auto& list = out[entry];
    for (const auto& item : items) {
      if (!item.is_string())
        throw InvalidArgument(std::string("expected lists of strings in ") + key);
      list.push_back(item.get<std::string>());
    }
  }
  return out;
}

void read_declarations(const json& body, auto& card) {
  for (const auto& item : array(body, "resources")) {
    RecoverySnapshotResource resource;
    resource.resource_id = text(item, "resource_id", true);
    resource.type = text(item, "type", true);
    resource.label = text(item, "label");
    resource.metadata = string_list_map(item, "metadata");
    resource.created_at = integer(item, "created_at");
    resource.updated_at = integer(item, "updated_at");
    for (const auto& value : array(item, "assets")) {
      RecoverySnapshotAsset asset;
      asset.asset_id = text(value, "asset_id", true);
      asset.original_filename = text(value, "original_filename");
      asset.media_type = text(value, "media_type");
      asset.byte_size = integer(value, "byte_size");
      asset.plaintext_sha256 = text(value, "plaintext_sha256");
      asset.created_at = integer(value, "created_at");
      asset.updated_at = integer(value, "updated_at");
      for (const auto& stored : array(value, "placements")) {
        RecoverySnapshotPlacement placement;
        placement.placement_id = text(stored, "placement_id", true);
        placement.location_id = text(stored, "location_id", true);
        placement.object_key = text(stored, "object_key", true);
        placement.encoding = placement_encoding(text(stored, "encoding"));
        placement.stored_byte_size = integer(stored, "stored_byte_size");
        placement.stored_sha256 = text(stored, "stored_sha256", true);
        placement.created_at = integer(stored, "created_at");
        asset.placements.push_back(std::move(placement));
      }
      resource.assets.push_back(std::move(asset));
    }
    card.resources.push_back(std::move(resource));
  }
  for (const auto& item : array(body, "locations")) {
    RecoverySnapshotLocation location;
    location.location_id = text(item, "location_id", true);
    location.name = text(item, "name", true);
    location.provider = location_provider(text(item, "provider"));
    location.configuration = string_map(item, "configuration");
    location.created_at = integer(item, "created_at");
    location.updated_at = integer(item, "updated_at");
    card.locations.push_back(std::move(location));
  }
}

RecoverySnapshotCard card_from_json(const json& body, int version) {
  RecoverySnapshotCard card;
  if (body.contains("written_by_ai")) {
    if (!body.at("written_by_ai").is_boolean())
      throw InvalidArgument("written_by_ai must be a boolean");
    card.written_by_ai = body.at("written_by_ai").get<bool>();
  }
  card.card_id = text(body, "card_id", true);
  card.project_id = text(body, "project_id", true);
  card.project_name = text(body, "project_name", true);
  card.privacy_mode = card_privacy_mode(text(body, "privacy_mode"));
  card.title = text(body, "title");
  card.content = text(body, "content");
  std::vector<std::string> tags;
  for (const auto& tag : array(body, "tags")) {
    if (!tag.is_string() || !holder::core::is_valid_tag(tag.get<std::string>()))
      throw InvalidArgument("expected valid tags in tags");
    tags.push_back(tag.get<std::string>());
  }
  card.tags = holder::core::normalize_tags(tags);
  card.parent_card_id = nullable_text(body, "parent_card_id");
  if (card.parent_card_id && card.parent_card_id->empty())
    throw InvalidArgument("parent_card_id must not be empty");
  card.sort_key = number(body, "sort_key");
  card.created_at = integer(body, "created_at");
  card.updated_at = integer(body, "updated_at");
  for (const auto& item : array(body, "links")) {
    RecoverySnapshotLink link;
    link.target_type = link_target_type(text(item, "target_type"));
    link.target_id = text(item, "target_id", true);
    if (item.contains("target_project_id"))
      link.target_project_id = text(item, "target_project_id", true);
    if (link.target_type == RecoverySnapshotLinkTargetType::Identity && link.target_project_id &&
        *link.target_project_id != card.project_id)
      throw InvalidArgument("an identity must be in the card's project");
    link.kind = text(item, "kind", true);
    link.label = nullable_text(item, "label");
    card.links.push_back(std::move(link));
  }
  for (const auto& item : array(body, "milestones")) {
    RecoverySnapshotMilestone milestone;
    for (const auto& value : array(item, "dates")) {
      MilestoneDate date{text(value, "role", true), std::nullopt, std::nullopt};
      if (value.contains("date")) date.date = text(value, "date");
      if (value.contains("datetime")) date.datetime = text(value, "datetime");
      try {
        holder::model::validate_milestone_date({date.role, date.date, date.datetime});
      } catch (const std::invalid_argument& error) {
        throw InvalidArgument(error.what());
      }
      milestone.dates.push_back(std::move(date));
    }
    if (version >= WITH_MILESTONE_OUTCOMES) {
      milestone.resolution = milestone_resolution(text(item, "outcome", true));
    } else {
      if (item.contains("outcome"))
        throw InvalidArgument("milestone outcomes require recovery snapshot version 4");
      milestone.resolution = {MilestoneResolutionOutcome::Outstanding};
    }
    if (version >= WITH_MILESTONE_PEOPLE) {
      for (const auto& person : array(item, "people"))
        milestone.people.push_back(
            {text(person, "identity_id", true), milestone_person_role(text(person, "role", true))}
        );
      (void)to_people(milestone.people);
    } else if (item.contains("people")) {
      throw InvalidArgument("milestone people require recovery snapshot version 3");
    }
    milestone.kind = nullable_text(item, "kind");
    milestone.description = nullable_text(item, "description");
    card.milestones.push_back(std::move(milestone));
  }
  if (version >= WITH_CARD_TYPES) {
    card.card_type = nullable_text(body, "card_type");
    if (card.card_type && card.card_type->empty())
      throw InvalidArgument("card_type must not be empty");
    if (const auto& prompted = field(body, "prompted"); !prompted.is_null())
      card.prompted = CardPrompt{
          text(prompted, "prompt"),
          nullable_text(prompted, "provider"),
          nullable_text(prompted, "model"),
          nullable_text(prompted, "outcome"),
          nullable_text(prompted, "failure"),
          nullable_text(prompted, "proposal")
      };
  } else if (body.contains("card_type") || body.contains("prompted")) {
    throw InvalidArgument("card types require recovery snapshot version 5");
  }
  read_declarations(body, card);
  return card;
}

json decode_line(const std::string& line) {
  json body;
  try {
    body = json::parse(line);
  } catch (const json::parse_error&) {
    throw InvalidArgument("a recovery snapshot line is not JSON");
  }
  if (!body.is_object() || body.value("format", json()) != FORMAT)
    throw InvalidArgument("a line is not from a recovery snapshot");
  const auto version = integer(body, "version");
  if (version < CARDS_ONLY || version > WITH_CARD_TYPES)
    throw InvalidArgument("a recovery snapshot line has a version this device cannot read");
  const int kinds = body.contains("card") + body.contains("claim") + body.contains("identity");
  if (kinds != 1 || (version == CARDS_ONLY && !body.contains("card")))
    throw InvalidArgument("expected exactly one recovery record of a supported kind");
  return body;
}

// -- The snapshot's records as core's, for restore --

holder::model::Location to_model(
    const RecoverySnapshotLocation& location,
    const std::string& project_id
) {
  return {
      location.location_id,
      project_id,
      location.name,
      name(location.provider), // LCOV_EXCL_LINE - GCC cleanup-only counter
      location.configuration, // LCOV_EXCL_LINE - GCC cleanup-only counter
      location.created_at,
      location.updated_at
  };
}

holder::model::ResourceBundle to_model(
    const RecoverySnapshotResource& resource,
    const std::string& project_id
) {
  holder::model::ResourceBundle bundle;
  bundle.resource = {
      resource.resource_id,
      project_id,
      resource.type,
      resource.label,
      resource.metadata,
      resource.created_at,
      resource.updated_at
  };
  for (const auto& asset : resource.assets) {
    holder::model::Asset item{
        asset.asset_id,
        resource.resource_id,
        asset.original_filename,
        asset.media_type,
        asset.byte_size,
        asset.plaintext_sha256,
        asset.created_at,
        asset.updated_at,
        {}
    };
    for (const auto& placement : asset.placements) {
      item.placements.push_back(
          {placement.placement_id,
           asset.asset_id,
           placement.location_id,
           placement.object_key,
           name(placement.encoding), // LCOV_EXCL_LINE - GCC cleanup-only counter
           placement.stored_byte_size, // LCOV_EXCL_LINE - GCC cleanup-only counter
           placement.stored_sha256,
           placement.created_at}
      );
    }
    bundle.assets.push_back(std::move(item));
  }
  return bundle;
}

holder::card::BatchCardInput to_model(RecoverySnapshotCard card) {
  holder::card::BatchCardInput item;
  item.card_id = card.card_id;
  item.title = card.title;
  item.content = std::move(card.content);
  item.tags = std::move(card.tags);
  item.card_type = std::move(card.card_type);
  item.prompted = std::move(card.prompted);
  item.written_by_ai = card.written_by_ai;
  item.created_at = card.created_at;
  item.updated_at = card.updated_at;
  item.parent_card_id = card.parent_card_id;
  item.sort_key = card.sort_key;
  for (const auto& link : card.links) {
    holder::model::CardLink out;
    out.to_card_id = link.target_id;
    out.to_type = name(link.target_type);
    out.kind = link.kind;
    out.label = link.label;
    if (link.target_project_id != card.project_id) out.target_project_id = link.target_project_id;
    item.links.push_back(std::move(out));
  }
  for (const auto& milestone : card.milestones) {
    holder::model::Milestone out;
    for (const auto& date : milestone.dates)
      out.dates.push_back({date.role, date.date, date.datetime});
    out.people = to_people(milestone.people);
    out.outcome = milestone_outcome(milestone.resolution);
    out.kind = milestone.kind;
    out.description = milestone.description;
    item.milestones.push_back(std::move(out));
  }
  return item;
}

void replace_all(std::string& text, const std::string& from, const std::string& to) {
  for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
    text.replace(at, from.size(), to);
}

// Which commits a page belongs to, for comparing a backup with the project later. Hold the
// project's lock. A backup without them is still a backup, so this never throws.
void note_commits(const holder::model::Project& project, RecoverySnapshotPage& page) {
  try {
    git::GitRepo repo;
    repo.open_existing(project.root_path);
    page.synced_commit = repo.last_synced_oid("origin");
    if (repo.uncommitted_files().empty()) page.commit = repo.head_oid();
  } catch (const std::exception& error) {
    spdlog::warn("Can't tell which commit a backup belongs to: {}", error.what());
  }
}

RecoverySnapshotPage read_page(
    holder_context& context,
    const holder::model::Project& project,
    std::optional<std::string> cursor,
    std::int32_t limit
) {
  const auto& project_id = project.project_id;
  const json scope = {{"project_id", project_id}, {"order", "recovery_snapshot"}};
  card::CardPageQuery query;
  query.order = card::CardPageOrder::UpdatedDesc;
  RecoverySnapshotPage out;
  // Only the first page chooses the format. Edits made between
  // pages must never produce a mixed-version backup. Keep the original bare
  // card cursors for v1 and the people: and cards: prefixes for v2.
  int version = WITH_PEOPLE;
  if (cursor && cursor->starts_with("v5:")) version = WITH_CARD_TYPES;
  if (cursor && cursor->starts_with("v4:")) version = WITH_MILESTONE_OUTCOMES;
  if (cursor && cursor->starts_with("v3:")) version = WITH_MILESTONE_PEOPLE;
  if (version >= WITH_MILESTONE_PEOPLE) cursor->erase(0, 3);
  auto next_cursor = [&](const std::string& phase, const json& fields) {
    const auto prefix = version >= WITH_MILESTONE_PEOPLE ? "v" + std::to_string(version) + ":" : "";
    out.next_cursor = prefix + phase + encode_cursor(fields);
  };
  std::string after;
  if (!cursor || cursor->starts_with("people:")) {
    if (cursor) {
      const auto key = json::parse(cursor_detail::from_hex(cursor->substr(7)), nullptr, false);
      if (!key.is_object() || key.value("query", json()) != scope)
        throw InvalidArgument("invalid recovery cursor");
      after = text(key, "after", true);
      if (!after.starts_with("identity/") && !after.starts_with("claim/"))
        throw InvalidArgument("invalid recovery cursor");
    }
    identity::IdentityStore store(context.db, context.git);
    const auto records =
        identity::IdentityStore::RecoveryReader(store, project_id).read(after, limit + 1);
    if (!cursor) version = snapshot_version(context, project_id, !records.empty());
    for (const auto& record : records) {
      if (out.lines.size() == static_cast<std::size_t>(limit)) {
        next_cursor("people:", {{"query", scope}, {"after", after}});
        return out;
      }
      out.lines.push_back(encode_record(context, project_id, record, version));
      after = record_key(record);
    }
  } else if (cursor->starts_with("cards:")) {
    query.cursor = decode_cursor(cursor->substr(6), scope, query.order);
  } else {
    if (version >= WITH_MILESTONE_PEOPLE) throw InvalidArgument("invalid recovery cursor");
    version = CARDS_ONLY;
    query.cursor = decode_cursor(*cursor, scope, query.order);
  }
  const int remaining = limit - static_cast<int>(out.lines.size());
  auto page = card_store(context)
                  .list_collection_page(project_id, query, std::max(1, remaining), remaining > 0);
  if (!remaining) {
    if (!page.cards.empty()) next_cursor("people:", {{"query", scope}, {"after", after}});
    return out;
  }
  for (auto& [card, body] : page.cards) {
    out.cards.push_back(to_snapshot(context, project, card, std::move(body), version));
    out.lines.push_back(encode_line(out.cards.back(), version));
  }
  if (page.next_cursor) {
    next_cursor(
        version == CARDS_ONLY ? "" : "cards:",
        cursor_fields(scope, query.order, *page.next_cursor)
    );
  }
  return out;
}

RecoverySnapshotPage read(
    holder_context& context,
    const std::string& project_id,
    std::optional<std::string> cursor,
    std::int32_t limit
) {
  require_read(context, project_id);
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("project not found: " + project_id);
  const auto mutex = git::repo_mutex_for(project->root_path);
  const std::lock_guard guard(*mutex);
  auto page = read_page(context, *project, std::move(cursor), limit);
  // Last: reading can undo a pull that was interrupted, which changes the last commit.
  note_commits(*project, page);
  return page;
}

// Where a card that is left out of a restore is.
struct CardHere {
  std::string project_id;
  std::string card_id;
};

// How a backup is restored, rather than a copy made.
struct Backup {
  std::optional<std::string> into; // The project that the cards go into, if it's here.
  std::optional<std::string> project_id; // Otherwise, the ID of the new one.
  bool keep_ids = false;
  std::map<std::string, CardHere> left_out; // Cards of the backup that aren't added, by their ID.
  std::map<std::string, std::string> new_ids; // Filled in, for cards that are added.
};

bool is_used(holder_context& context, const char* sql, const std::string& id) {
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(context.db.handle(), sql, -1, &statement, nullptr) != SQLITE_OK)
    throw Error(sqlite3_errmsg(context.db.handle())); // LCOV_EXCL_LINE
  sqlite3_bind_text(statement, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  const int result = sqlite3_step(statement);
  sqlite3_finalize(statement);
  if (result != SQLITE_ROW && result != SQLITE_DONE)
    throw Error(sqlite3_errmsg(context.db.handle())); // LCOV_EXCL_LINE
  return result == SQLITE_ROW;
}

Project restore(
    holder_context& context,
    const std::string& project_name,
    const std::string& commit_message,
    NewProjectPrivacyMode privacy_mode,
    std::istream& snapshot,
    const std::optional<std::filesystem::path>& asset_directory = std::nullopt,
    Backup* backup = nullptr
) {
  const bool keep_ids = backup && backup->keep_ids;
  // Two things on this device can't have the same ID. And the name of a file is made from it, so
  // whatever else a backup has there isn't used.
  const auto id_here = [&](const std::string& id, const char* used) {
    return keep_ids && can_be_kept(id) && !is_used(context, used, id) ? id
                                                                      : holder::identity::uuid_v4();
  };
  // Keep the people and claims for remapping. Card bodies and resource
  // declarations stay in the input and are reread by offset when needed.
  // The first declaration for each resource and location wins.
  RecoveryPeople people(keep_ids);
  std::string source_project;
  int version = 0;
  std::vector<std::streampos> offsets;
  std::vector<std::size_t> card_records;
  std::vector<holder::card::BatchCardPlacement> cards;
  std::set<std::string> card_ids;
  std::map<std::string, std::size_t> locations;
  std::map<std::string, std::size_t> resources;
  std::set<std::size_t> location_records;
  std::set<std::size_t> resource_records;
  std::set<std::string> required_locations;
  std::map<std::string, long long> payloads;
  std::string line;
  while (snapshot) {
    const auto offset = snapshot.tellg();
    if (!std::getline(snapshot, line)) break;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    auto row = decode_line(line);
    const auto current_version = integer(row, "version");
    if (version && version != current_version)
      throw InvalidArgument("mixed recovery snapshot versions");
    version = static_cast<int>(current_version);
    const auto kind = row.contains("card")       ? "card"
                      : row.contains("identity") ? "identity"
                                                 : "claim";
    const auto& body = field(row, kind);
    const auto owner = text(body, "project_id", true);
    if (!source_project.empty() && owner != source_project)
      throw InvalidArgument("a recovery snapshot must contain only one project");
    source_project = owner;
    const auto index = offsets.size();
    offsets.push_back(offset);
    Declarations declarations;
    if (row.contains("card")) {
      auto card = card_from_json(body, version);
      if (!card_ids.insert(card.card_id).second)
        throw InvalidArgument("a recovery snapshot holds a card twice: " + card.card_id);
      if (backup && backup->left_out.contains(card.card_id)) continue;
      for (const auto& link : card.links)
        if (link.target_type == RecoverySnapshotLinkTargetType::Identity)
          people.note_person_link(link.target_id);
      for (const auto& milestone : card.milestones)
        for (const auto& person : milestone.people)
          people.note_person_link(person.identity_id);
      card_records.push_back(index);
      cards.push_back({std::move(card.card_id), std::move(card.parent_card_id), card.sort_key});
      declarations = {std::move(card.resources), std::move(card.locations)};
    } else {
      try {
        if (row.contains("identity")) {
          people.add(identity::parse_identity(body.dump()));
          continue;
        }
        people.add(identity::parse_claim(body.dump()));
      } catch (const std::invalid_argument& error) {
        throw InvalidArgument(error.what());
      }
      read_declarations(row, declarations);
    }
    for (const auto& location : declarations.locations)
      if (locations.try_emplace(location.location_id, index).second) location_records.insert(index);
    for (const auto& resource : declarations.resources) {
      if (!resources.try_emplace(resource.resource_id, index).second) continue;
      resource_records.insert(index);
      for (const auto& asset : resource.assets) {
        if (asset_directory) {
          const auto& digest = asset.plaintext_sha256;
          if (asset.byte_size < 0 || digest.size() != 64 ||
              !std::ranges::all_of(digest, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
              }))
            throw InvalidArgument("invalid recovery bundle asset metadata");
          const auto [existing, inserted] = payloads.emplace(digest, asset.byte_size);
          if (!inserted && existing->second != asset.byte_size)
            throw InvalidArgument("conflicting recovery bundle asset sizes");
        } else {
          for (const auto& placement : asset.placements)
            required_locations.insert(placement.location_id);
        }
      }
    }
  }
  if (snapshot.bad() || !snapshot.eof()) throw Error("could not read recovery snapshot");
  for (const auto& id : required_locations) {
    if (!locations.contains(id))
      throw InvalidArgument(
          "a resource's placement names a storage location the snapshot does not hold: " + id
      );
  }
  people.prepare();
  card_ids.clear();
  required_locations.clear();
  const auto read_row = [&](std::size_t index) {
    snapshot.clear();
    snapshot.seekg(offsets[index]);
    if (!std::getline(snapshot, line)) throw Error("could not read recovery snapshot card");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return decode_line(line);
  };
  const auto declarations_at = [&](std::size_t index) {
    const auto row = read_row(index);
    Declarations result;
    read_declarations(row.contains("card") ? field(row, "card") : row, result);
    return result;
  };
  const auto read_card = [&](std::size_t index) {
    auto card = card_from_json(field(read_row(card_records.at(index)), "card"), version);
    if (card.card_id != cards[index].card_id)
      throw Error("recovery snapshot changed during restore");
    return card;
  };

  const bool is_new = !backup || !backup->into;
  NewProject project;
  project.name = project_name;
  project.privacy_mode = privacy_mode;
  if (backup) project.project_id = backup->project_id;
  const auto created = is_new ? create_project(context, project)
                              : get_project(context, *backup->into);
  const auto storage_root = context.data_dir / "resource-store";
  try {
    std::map<std::string, std::string> location_ids;
    std::string local_location_id;
    if (asset_directory) {
      if (!payloads.empty()) {
        holder::resource::LocalDirectoryProvider provider(storage_root);
        for (const auto& [digest, size] : payloads) {
          const auto source = *asset_directory / digest;
          if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(source)))
            throw DataCorrupted("recovery bundle asset is missing: " + digest);
          try {
            provider.put(created.project_id + "/" + digest, source, size, digest);
          } catch (const holder::resource::StorageError& error) {
            if (error.code() == holder::resource::StorageErrorCode::Integrity)
              throw DataCorrupted(error.what());
            throw;
          }
        }
        local_location_id = holder::identity::uuid_v4();
        const auto now = now_epoch_seconds();
        holder::resource::LocationStore(context.db, nullptr, context.git)
            .put(
                {local_location_id,
                 created.project_id,
                 "Recovery bundle assets",
                 "local_directory",
                 {},
                 now,
                 now}
            );
      }
    } else {
      holder::resource::LocationStore location_store(context.db, nullptr, context.git);
      for (const auto index : location_records) {
        const auto record = declarations_at(index);
        for (const auto& location : record.locations) {
          const auto found = locations.find(location.location_id);
          if (found == locations.end() || found->second != index) continue;
          locations.erase(found);
          auto model = to_model(location, created.project_id);
          if (const auto here =
                  holder::resource::LocationRepo(context.db).get(location.location_id);
              keep_ids && here && here->project_id == created.project_id) {
            location_ids[location.location_id] = location.location_id;
            continue;
          }
          model.location_id = location_ids[location.location_id] = id_here(
              location.location_id,
              "SELECT 1 FROM storage_locations WHERE location_id = ?;"
          );
          location_store.put(model);
        }
      }
    }
    std::map<std::string, std::string> resource_ids;
    holder::resource::ResourceStore resource_store(context.db, nullptr, context.git);
    for (const auto index : resource_records) {
      const auto record = declarations_at(index);
      for (const auto& resource : record.resources) {
        const auto found = resources.find(resource.resource_id);
        if (found == resources.end() || found->second != index) continue;
        resources.erase(found);
        auto bundle = to_model(resource, created.project_id);
        if (const auto here = holder::resource::ResourceRepo(context.db).get(resource.resource_id);
            keep_ids && here && here->project_id == created.project_id) {
          resource_ids[resource.resource_id] = resource.resource_id;
          continue;
        }
        bundle.resource.resource_id = resource_ids[resource.resource_id] =
            id_here(resource.resource_id, "SELECT 1 FROM resources WHERE resource_id = ?;");
        for (auto& asset : bundle.assets) {
          asset.asset_id = id_here(asset.asset_id, "SELECT 1 FROM assets WHERE asset_id = ?;");
          asset.resource_id = bundle.resource.resource_id;
          if (asset_directory) {
            asset.placements = {
                {holder::identity::uuid_v4(),
                 asset.asset_id,
                 local_location_id,
                 created.project_id + "/" + asset.plaintext_sha256,
                 "plain",
                 asset.byte_size,
                 asset.plaintext_sha256,
                 asset.created_at}
            };
            continue;
          }
          for (auto& placement : asset.placements) {
            placement.placement_id = id_here(
                placement.placement_id,
                "SELECT 1 FROM asset_placements WHERE placement_id = ?;"
            );
            placement.asset_id = asset.asset_id;
            placement.location_id = location_ids.at(placement.location_id);
          }
        }
        resource_store.put(bundle);
      }
    }
    std::map<std::string, std::string> kept_cards;
    if (keep_ids)
      for (const auto& card : cards)
        kept_cards[card.card_id] = id_here(card.card_id, "SELECT 1 FROM cards WHERE card_id = ?;");
    std::map<std::string, std::string> parents_here;
    if (backup)
      for (const auto& [id, there] : backup->left_out) {
        if (there.project_id != created.project_id) continue;
        if (const auto card = holder::card::CardRepo(context.db).get(there.card_id);
            card && !card->deleted_at)
          parents_here[id] = there.card_id;
      }
    holder::card::BatchCardInput item;
    auto restored_cards = card_store(context).create_batch(
        created.project_id,
        cards,
        [&](std::size_t index) -> const holder::card::BatchCardInput& {
          item = to_model(read_card(index));
          for (const auto& [old_id, new_id] : resource_ids) {
            const auto from = "holder://resource/" + old_id;
            const auto to = "holder://resource/" + new_id;
            replace_all(item.content, from, to);
            if (item.prompted) replace_all(item.prompted->prompt, from, to);
          }
          if (backup)
            for (auto& link : item.links) {
              if (link.to_type != "card" || link.target_project_id) continue;
              const auto there = backup->left_out.find(link.to_card_id);
              if (there == backup->left_out.end()) continue;
              link.target_project_id = there->second.project_id;
              link.to_card_id = there->second.card_id;
            }
          return item;
        },
        holder::identity::uuid_v4,
        commit_message,
        resource_ids,
        people.identity_ids(),
        kept_cards,
        parents_here
    );
    if (backup) {
      backup->new_ids = restored_cards;
      for (const auto& [id, card] : backup->left_out)
        restored_cards.emplace(id, card.card_id);
      if (!is_new) people.leave_out_known(context, created.project_id);
    }
    people.restore(context, created.project_id, std::move(restored_cards), std::move(resource_ids));
  } catch (...) {
    // What is in a project that was here stays: restoring again carries on from there.
    if (!is_new) throw;
    // The project was made only for this restore: leave nothing of it behind.
    try {
      delete_project(context, created.project_id);
    } catch (...) {
    }
    std::error_code ignored;
    std::filesystem::remove_all(created.root_path, ignored);
    if (asset_directory) std::filesystem::remove_all(storage_root / created.project_id, ignored);
    throw;
  }
  return get_project(context, created.project_id);
}

std::string id_of_backup(const std::string& snapshot) {
  git_oid id{};
  if (git_odb_hash(&id, snapshot.data(), snapshot.size(), GIT_OBJECT_BLOB) != 0)
    throw Error("could not identify the backup"); // LCOV_EXCL_LINE
  return git_oid_tostr_s(&id);
}

struct Row {
  json fields;
  std::optional<RecoverySnapshotCard> card;
};

// Calls use for each record of a backup.
void for_each_row(const std::string& snapshot, const std::function<void(const Row&)>& use) {
  std::istringstream input(snapshot);
  for (std::string line; std::getline(input, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    Row row{decode_line(line), std::nullopt};
    if (row.fields.contains("card"))
      row.card =
          card_from_json(row.fields.at("card"), static_cast<int>(integer(row.fields, "version")));
    use(row);
  }
}

std::string project_of(const Row& row) {
  for (const auto* kind : {"card", "identity", "claim"})
    if (row.fields.contains(kind)) return text(row.fields.at(kind), "project_id", true);
  throw InvalidArgument("a recovery snapshot holds an unknown record");
}

std::string trimmed(const std::string& value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  return first == std::string::npos
             ? std::string{}
             : value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

// Whether the card that is here says what the backup's does.
bool reads_the_same(
    holder_context& context,
    const holder::model::Card& here,
    const RecoverySnapshotCard& card
) {
  const auto text = card_store(context).get_text(here);
  return text && (text->title.empty() ? here.title : text->title) == card.title &&
         text->content == card.content && text->tags == card.tags &&
         text->card_type == card.card_type;
}

// Whether everything the backup says about people is in the project.
bool has_people(holder_context& context, const std::string& project_id, const std::string& lines) {
  identity::IdentityStore store(context.db, context.git);
  bool all = true;
  for_each_row(lines, [&](const Row& row) {
    if (!all || row.card) return;
    if (row.fields.contains("identity")) {
      const auto person = identity::parse_identity(row.fields.at("identity").dump());
      all = store.get(project_id, person.identity_id) == person;
    } else {
      const auto claim = identity::parse_claim(row.fields.at("claim").dump());
      all = store.get_claim(project_id, claim.claim_id) == claim;
    }
  });
  return all;
}

// Holder's own welcome card, if nothing was done with it. This device's Home has one.
std::optional<std::string> untouched_welcome(const std::string& snapshot) {
  std::optional<std::string> welcome;
  std::set<std::string> in_use;
  for_each_row(snapshot, [&](const Row& row) {
    if (!row.card) return;
    const auto& card = *row.card;
    if (card.parent_card_id) in_use.insert(*card.parent_card_id);
    for (const auto& link : card.links)
      in_use.insert(link.target_id);
    if (card.title == holder::project::welcome_card_title() &&
        trimmed(card.content) == trimmed(std::string(WELCOME_CARD)) && card.links.empty() &&
        card.milestones.empty() && card.tags.empty())
      welcome = card.card_id;
  });
  return welcome && !in_use.contains(*welcome) ? welcome : std::nullopt;
}

bool has_commit(const holder::model::Project& project, const std::string& commit) {
  git::GitRepo repo;
  repo.open_existing(project.root_path);
  return repo.head_contains_commit(commit);
}

RestoredBackup restore(holder_context& context, const BackupRestore& request) {
  const auto source = project_of([&] {
    std::optional<Row> first;
    for_each_row(request.snapshot, [&](const Row& row) {
      if (!first) first = row;
    });
    if (!first) throw InvalidArgument("the backup is empty");
    return *first;
  }());
  if (!identity::is_valid_uuid(source)) throw InvalidArgument("the backup names no project");
  const holder::project::ProjectRepo projects(context.db);
  const auto here = projects.get(source);
  holder::project::RestoredBackup
      note{id_of_backup(request.snapshot), source, request.commit, request.synced_commit, {}};
  const auto restored = [&](const std::string& project_id, std::int32_t added) {
    std::int32_t in_trash = 0;
    for_each_row(request.snapshot, [&](const Row& row) {
      if (!row.card) return;
      const auto now = note.new_ids.find(row.card->card_id);
      const auto card = card_store(context).get(
          now == note.new_ids.end() ? row.card->card_id : now->second
      );
      if (card && card->project_id == project_id && card->deleted_at) ++in_trash;
    });
    return RestoredBackup{get_project(context, project_id), added, in_trash};
  };
  // It has had everything in the backup. What isn't there now was changed or removed since.
  if (here && request.commit && has_commit(*here, *request.commit)) return restored(source, 0);

  std::optional<holder::model::Project> home;
  std::optional<holder::model::Project> earlier;
  for (const auto& project : projects.list()) {
    if (holder::home::is_home(project)) home = project;
    for (const auto& backup : holder::project::restored_backups(project))
      if (backup.id == note.id) {
        earlier = project;
        note.new_ids = backup.new_ids;
      }
  }
  if (earlier && earlier->project_id != source &&
      (!home || earlier->project_id != home->project_id))
    return restored(earlier->project_id, 0);

  Backup backup;
  if (earlier) {
    backup.into = earlier->project_id;
  } else if (!here && request.is_home && home) {
    backup.into = home->project_id;
  } else if (!here) {
    backup.project_id = source;
  }
  backup.keep_ids = backup.into || backup.project_id;
  if (backup.into) {
    require_read(context, *backup.into);
    const auto into = *projects.get(*backup.into);
    if (holder::home::is_taking_in(into) || holder::home::is_copying(into))
      throw Conflict("this device's Home is taking in another one");
    if (request.is_home && home && into.project_id == home->project_id)
      if (const auto welcome = untouched_welcome(request.snapshot))
        backup.left_out[*welcome] = {into.project_id, *welcome};
  } else if (here) {
    require_read(context, source);
  }

  std::int32_t cards = 0;
  const auto where = backup.into ? *backup.into : source;
  for_each_row(request.snapshot, [&](const Row& row) {
    if (!row.card) return;
    ++cards;
    const auto id = note.new_ids.contains(row.card->card_id) ? note.new_ids.at(row.card->card_id)
                                                             : row.card->card_id;
    const auto card = card_store(context).get(id);
    if (!card || card->project_id != where) return;
    if (earlier || reads_the_same(context, *card, *row.card))
      backup.left_out[row.card->card_id] = {where, id};
  });
  const auto added = cards - static_cast<std::int32_t>(backup.left_out.size());
  if (added == 0 && (here || backup.into) &&
      (earlier || has_people(context, where, request.snapshot)))
    return restored(where, 0);

  std::istringstream input(request.snapshot);
  const auto project = restore(
      context,
      request.project_name,
      request.commit_message,
      request.privacy_mode == BackupRestorePrivacyMode::EncryptedGit
          ? NewProjectPrivacyMode::EncryptedGit
          : NewProjectPrivacyMode::Plain,
      input,
      std::nullopt,
      &backup
  );
  for (const auto& [before, after] : backup.new_ids)
    if (before != after) note.new_ids[before] = after;
  holder::project::note_restored_backup(*projects.get(project.project_id), note);
  // Cards in other projects may link to ones that are now in this device's Home.
  if (context.git != nullptr && home)
    for (const auto& in_home : holder::project::restored_backups(*home))
      if (!projects.get(in_home.project_id))
        holder::home::point_links_at(context.db, *context.git, in_home.project_id, *home);
  return restored(project.project_id, added);
}

void visit_recovery_snapshot(
    holder_context& context,
    const std::string& project_id,
    const std::function<void(std::size_t)>& check_body,
    const std::function<void(std::string_view)>& write
) {
  // A backup of a project that was left unread would be empty.
  require_read(context, project_id);
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("project not found: " + project_id);
  // Authenticate the project and finish any pending indexing before the
  // read transaction. The same repository lock covers both phases.
  identity::IdentityStore people(context.db, context.git);
  identity::IdentityStore::RecoveryReader reader(people, project_id);
  holder::platform::Tx transaction(context.db, holder::platform::Tx::Mode::Read);
  constexpr int batch = 64;
  auto records = reader.read({}, batch);
  const auto version = snapshot_version(context, project_id, !records.empty());
  while (!records.empty()) {
    for (const auto& record : records)
      write(encode_record(context, project_id, record, version));
    if (records.size() < batch) break;
    records = reader.read(record_key(records.back()), batch);
  }

  auto store = card_store(context);
  holder::card::CardPageQuery query;
  query.order = holder::card::CardPageOrder::UpdatedDesc;
  do {
    query.cursor = store.visit_collection_page(
        project_id,
        query,
        128,
        true,
        [&](const holder::model::Card& card, holder::card::CardText&& text) {
          // JSON escapes can only add bytes to the body; reject an obvious overflow
          // before gathering related records or encoding the line.
          check_body(text.content.size());
          write(encode_line(to_snapshot(context, *project, card, std::move(text), version), version)
          );
        }
    );
  } while (query.cursor);
  transaction.commit();
}

} // namespace

std::string capture_recovery_snapshot(
    holder_context& context,
    const std::string& project_id,
    std::size_t max_bytes
) {
  std::string snapshot;
  const auto check_budget = [&](std::size_t bytes) {
    if (bytes >= max_bytes - snapshot.size())
      throw std::length_error("project recovery snapshot exceeds the export size limit");
  };
  visit_recovery_snapshot(context, project_id, check_budget, [&](std::string_view line) {
    check_budget(line.size());
    snapshot.append(line);
    snapshot.push_back('\n');
  });
  return snapshot;
}

void write_recovery_snapshot(
    holder_context& context,
    const std::string& project_id,
    const std::function<void(std::string_view)>& write
) {
  visit_recovery_snapshot(
      context,
      project_id,
      [](std::size_t) {
      },
      write
  );
}

RecoverySnapshotPage read_recovery_snapshot(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> cursor,
    std::int32_t limit
) {
  return with_contract_errors([&] {
    return read(context, project_id, std::move(cursor), limit);
  });
}

Project restore_recovery_snapshot(holder_context& context, const RecoverySnapshotRestore& request) {
  return with_contract_errors([&] {
    std::istringstream input(request.snapshot);
    const auto privacy = request.privacy_mode == RecoverySnapshotRestorePrivacyMode::EncryptedGit
                             ? NewProjectPrivacyMode::EncryptedGit
                             : NewProjectPrivacyMode::Plain;
    return restore(context, request.project_name, request.commit_message, privacy, input);
  });
}

RestoredBackup restore_backup(holder_context& context, const BackupRestore& request) {
  return with_contract_errors([&] {
    return restore(context, request);
  });
}

Project restore_recovery_snapshot_file(
    holder_context& context,
    std::string snapshot_path,
    std::string project_name,
    std::optional<std::string> asset_directory
) {
  return with_contract_errors([&] {
    std::ifstream input(utf8_path(snapshot_path), std::ios::binary);
    if (!input) throw InvalidArgument("could not open the recovery snapshot file");
    if (asset_directory && (context.data_dir.empty() || !context.registry_path.empty()))
      throw InvalidArgument("recovery bundles require a private workspace");
    return restore(
        context,
        project_name,
        asset_directory ? "Restore project recovery bundle" : "Restore project recovery snapshot",
        NewProjectPrivacyMode::Plain,
        input,
        asset_directory ? std::optional{utf8_path(*asset_directory)} : std::nullopt
    );
  });
}

Project restore_recovery_bundle(
    holder_context& context,
    const RecoverySnapshotRestore& request,
    std::string asset_directory
) {
  return with_contract_errors([&] {
    if (context.data_dir.empty() || !context.registry_path.empty() ||
        request.privacy_mode != RecoverySnapshotRestorePrivacyMode::Plain)
      throw InvalidArgument("recovery bundles require a private workspace and a plain project");
    std::istringstream input(request.snapshot);
    return restore(
        context,
        request.project_name,
        request.commit_message,
        NewProjectPrivacyMode::Plain,
        input,
        utf8_path(asset_directory)
    );
  });
}

} // namespace holder::contract
