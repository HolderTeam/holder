// Generated from contract/interface (cards, extractions, history, identities, links, milestones,
// resources, search, text, trash) by compiler. Do not edit; change the contract, then run make -C
// contract update.
//
// Live MCP tool bindings.
#pragma once
#include "api/generated/ContractJson.h"
#include <functional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
namespace contract_json {
template <> struct codec<holder::contract::CompareCardHistoryMode> {
  static json encode(holder::contract::CompareCardHistoryMode value) {
    switch (value) {
    case holder::contract::CompareCardHistoryMode::Since:
      return "since";
    case holder::contract::CompareCardHistoryMode::Change:
      return "change";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CompareCardHistoryMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "since") return holder::contract::CompareCardHistoryMode::Since;
    if (text == "change") return holder::contract::CompareCardHistoryMode::Change;
    throw std::invalid_argument("must be one of since, change");
  }
};

template <> struct codec<holder::contract::ListCardsOrder> {
  static json encode(holder::contract::ListCardsOrder value) {
    switch (value) {
    case holder::contract::ListCardsOrder::CardIdAsc:
      return "card_id_asc";
    case holder::contract::ListCardsOrder::UpdatedDesc:
      return "updated_desc";
    case holder::contract::ListCardsOrder::SortKeyAsc:
      return "sort_key_asc";
    case holder::contract::ListCardsOrder::CreatedDesc:
      return "created_desc";
    case holder::contract::ListCardsOrder::TitleAsc:
      return "title_asc";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListCardsOrder decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card_id_asc") return holder::contract::ListCardsOrder::CardIdAsc;
    if (text == "updated_desc") return holder::contract::ListCardsOrder::UpdatedDesc;
    if (text == "sort_key_asc") return holder::contract::ListCardsOrder::SortKeyAsc;
    if (text == "created_desc") return holder::contract::ListCardsOrder::CreatedDesc;
    if (text == "title_asc") return holder::contract::ListCardsOrder::TitleAsc;
    throw std::invalid_argument(
        "must be one of card_id_asc, updated_desc, sort_key_asc, created_desc, title_asc"
    );
  }
};

template <> struct codec<holder::contract::ListCardsCardType> {
  static json encode(holder::contract::ListCardsCardType value) {
    switch (value) {
    case holder::contract::ListCardsCardType::Any:
      return "any";
    case holder::contract::ListCardsCardType::Ai:
      return "ai";
    case holder::contract::ListCardsCardType::Thread:
      return "thread";
    case holder::contract::ListCardsCardType::Script:
      return "script";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListCardsCardType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "any") return holder::contract::ListCardsCardType::Any;
    if (text == "ai") return holder::contract::ListCardsCardType::Ai;
    if (text == "thread") return holder::contract::ListCardsCardType::Thread;
    if (text == "script") return holder::contract::ListCardsCardType::Script;
    throw std::invalid_argument("must be one of any, ai, thread, script");
  }
};

template <> struct codec<holder::contract::ListClaimsObjectType> {
  static json encode(holder::contract::ListClaimsObjectType value) {
    switch (value) {
    case holder::contract::ListClaimsObjectType::Identity:
      return "identity";
    case holder::contract::ListClaimsObjectType::Card:
      return "card";
    case holder::contract::ListClaimsObjectType::Resource:
      return "resource";
    case holder::contract::ListClaimsObjectType::Claim:
      return "claim";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListClaimsObjectType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "identity") return holder::contract::ListClaimsObjectType::Identity;
    if (text == "card") return holder::contract::ListClaimsObjectType::Card;
    if (text == "resource") return holder::contract::ListClaimsObjectType::Resource;
    if (text == "claim") return holder::contract::ListClaimsObjectType::Claim;
    throw std::invalid_argument("must be one of identity, card, resource, claim");
  }
};

template <> struct codec<holder::contract::ListClaimsScope> {
  static json encode(holder::contract::ListClaimsScope value) {
    switch (value) {
    case holder::contract::ListClaimsScope::About:
      return "about";
    case holder::contract::ListClaimsScope::Incoming:
      return "incoming";
    case holder::contract::ListClaimsScope::Relationships:
      return "relationships";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListClaimsScope decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "about") return holder::contract::ListClaimsScope::About;
    if (text == "incoming") return holder::contract::ListClaimsScope::Incoming;
    if (text == "relationships") return holder::contract::ListClaimsScope::Relationships;
    throw std::invalid_argument("must be one of about, incoming, relationships");
  }
};

template <> struct codec<holder::contract::ListIdentityAttributionsRole> {
  static json encode(holder::contract::ListIdentityAttributionsRole value) {
    switch (value) {
    case holder::contract::ListIdentityAttributionsRole::Creator:
      return "creator";
    case holder::contract::ListIdentityAttributionsRole::Sender:
      return "sender";
    case holder::contract::ListIdentityAttributionsRole::Recipient:
      return "recipient";
    case holder::contract::ListIdentityAttributionsRole::DepictedPerson:
      return "depicted_person";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListIdentityAttributionsRole decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "creator") return holder::contract::ListIdentityAttributionsRole::Creator;
    if (text == "sender") return holder::contract::ListIdentityAttributionsRole::Sender;
    if (text == "recipient") return holder::contract::ListIdentityAttributionsRole::Recipient;
    if (text == "depicted_person")
      return holder::contract::ListIdentityAttributionsRole::DepictedPerson;
    throw std::invalid_argument("must be one of creator, sender, recipient, depicted_person");
  }
};

template <> struct codec<holder::contract::ListIdentityMilestonesRole> {
  static json encode(holder::contract::ListIdentityMilestonesRole value) {
    switch (value) {
    case holder::contract::ListIdentityMilestonesRole::Any:
      return "any";
    case holder::contract::ListIdentityMilestonesRole::Participant:
      return "participant";
    case holder::contract::ListIdentityMilestonesRole::Responsible:
      return "responsible";
    case holder::contract::ListIdentityMilestonesRole::PromisedTo:
      return "promised_to";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListIdentityMilestonesRole decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "any") return holder::contract::ListIdentityMilestonesRole::Any;
    if (text == "participant") return holder::contract::ListIdentityMilestonesRole::Participant;
    if (text == "responsible") return holder::contract::ListIdentityMilestonesRole::Responsible;
    if (text == "promised_to") return holder::contract::ListIdentityMilestonesRole::PromisedTo;
    throw std::invalid_argument("must be one of any, participant, responsible, promised_to");
  }
};

template <> struct codec<holder::contract::ListIdentityMilestonesOutcome> {
  static json encode(holder::contract::ListIdentityMilestonesOutcome value) {
    switch (value) {
    case holder::contract::ListIdentityMilestonesOutcome::Any:
      return "any";
    case holder::contract::ListIdentityMilestonesOutcome::Outstanding:
      return "outstanding";
    case holder::contract::ListIdentityMilestonesOutcome::Completed:
      return "completed";
    case holder::contract::ListIdentityMilestonesOutcome::Cancelled:
      return "cancelled";
    case holder::contract::ListIdentityMilestonesOutcome::Skipped:
      return "skipped";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListIdentityMilestonesOutcome decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "any") return holder::contract::ListIdentityMilestonesOutcome::Any;
    if (text == "outstanding") return holder::contract::ListIdentityMilestonesOutcome::Outstanding;
    if (text == "completed") return holder::contract::ListIdentityMilestonesOutcome::Completed;
    if (text == "cancelled") return holder::contract::ListIdentityMilestonesOutcome::Cancelled;
    if (text == "skipped") return holder::contract::ListIdentityMilestonesOutcome::Skipped;
    throw std::invalid_argument("must be one of any, outstanding, completed, cancelled, skipped");
  }
};

template <> struct codec<holder::contract::ListProjectHistoryKind> {
  static json encode(holder::contract::ListProjectHistoryKind value) {
    switch (value) {
    case holder::contract::ListProjectHistoryKind::Card:
      return "card";
    case holder::contract::ListProjectHistoryKind::Resource:
      return "resource";
    case holder::contract::ListProjectHistoryKind::Location:
      return "location";
    case holder::contract::ListProjectHistoryKind::AiData:
      return "ai_data";
    case holder::contract::ListProjectHistoryKind::ProjectSettings:
      return "project_settings";
    case holder::contract::ListProjectHistoryKind::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListProjectHistoryKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::ListProjectHistoryKind::Card;
    if (text == "resource") return holder::contract::ListProjectHistoryKind::Resource;
    if (text == "location") return holder::contract::ListProjectHistoryKind::Location;
    if (text == "ai_data") return holder::contract::ListProjectHistoryKind::AiData;
    if (text == "project_settings")
      return holder::contract::ListProjectHistoryKind::ProjectSettings;
    if (text == "unknown") return holder::contract::ListProjectHistoryKind::Unknown;
    throw std::invalid_argument(
        "must be one of card, resource, location, ai_data, project_settings, unknown"
    );
  }
};

template <> struct codec<holder::contract::ListResourceAttributionsRole> {
  static json encode(holder::contract::ListResourceAttributionsRole value) {
    switch (value) {
    case holder::contract::ListResourceAttributionsRole::Creator:
      return "creator";
    case holder::contract::ListResourceAttributionsRole::Sender:
      return "sender";
    case holder::contract::ListResourceAttributionsRole::Recipient:
      return "recipient";
    case holder::contract::ListResourceAttributionsRole::DepictedPerson:
      return "depicted_person";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ListResourceAttributionsRole decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "creator") return holder::contract::ListResourceAttributionsRole::Creator;
    if (text == "sender") return holder::contract::ListResourceAttributionsRole::Sender;
    if (text == "recipient") return holder::contract::ListResourceAttributionsRole::Recipient;
    if (text == "depicted_person")
      return holder::contract::ListResourceAttributionsRole::DepictedPerson;
    throw std::invalid_argument("must be one of creator, sender, recipient, depicted_person");
  }
};

template <> struct codec<holder::contract::RemoveCardLinkTargetType> {
  static json encode(holder::contract::RemoveCardLinkTargetType value) {
    switch (value) {
    case holder::contract::RemoveCardLinkTargetType::Card:
      return "card";
    case holder::contract::RemoveCardLinkTargetType::AiMessage:
      return "ai_message";
    case holder::contract::RemoveCardLinkTargetType::AiThread:
      return "ai_thread";
    case holder::contract::RemoveCardLinkTargetType::Resource:
      return "resource";
    case holder::contract::RemoveCardLinkTargetType::Identity:
      return "identity";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RemoveCardLinkTargetType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::RemoveCardLinkTargetType::Card;
    if (text == "ai_message") return holder::contract::RemoveCardLinkTargetType::AiMessage;
    if (text == "ai_thread") return holder::contract::RemoveCardLinkTargetType::AiThread;
    if (text == "resource") return holder::contract::RemoveCardLinkTargetType::Resource;
    if (text == "identity") return holder::contract::RemoveCardLinkTargetType::Identity;
    throw std::invalid_argument("must be one of card, ai_message, ai_thread, resource, identity");
  }
};

template <> struct codec<holder::contract::TrashCardChildren> {
  static json encode(holder::contract::TrashCardChildren value) {
    switch (value) {
    case holder::contract::TrashCardChildren::Promote:
      return "promote";
    case holder::contract::TrashCardChildren::TrashSubtree:
      return "trash_subtree";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::TrashCardChildren decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "promote") return holder::contract::TrashCardChildren::Promote;
    if (text == "trash_subtree") return holder::contract::TrashCardChildren::TrashSubtree;
    throw std::invalid_argument("must be one of promote, trash_subtree");
  }
};

} // namespace contract_json
namespace holder::api::mcp {
inline bool is_asset_tool(std::string_view name) {
  (void)name;
  return name == "import_attachment" || name == "get_attachment_import" ||
         name == "download_attachment";
}
inline bool asset_tool_requires_write(std::string_view name) {
  (void)name;
  return name == "import_attachment";
}
inline std::span<const std::string_view> creation_receipt_fields(std::string_view name) {
  if (name == "add_card_milestone") {
    static constexpr std::string_view fields[] = {"card_id", "milestone_id"};
    return fields;
  }
  if (name == "add_claim") {
    static constexpr std::string_view fields[] = {"claim_id"};
    return fields;
  }
  if (name == "add_resource_attribution") {
    static constexpr std::string_view fields[] = {"claim_id"};
    return fields;
  }
  if (name == "confirm_git_author") {
    static constexpr std::string_view fields[] = {"claim_id"};
    return fields;
  }
  if (name == "create_card") {
    static constexpr std::string_view fields[] = {"card_id"};
    return fields;
  }
  if (name == "create_identity") {
    static constexpr std::string_view fields[] = {"identity_id"};
    return fields;
  }
  if (name == "create_resource") {
    static constexpr std::string_view fields[] = {"resource_id"};
    return fields;
  }
  if (name == "decide_identity_match") {
    static constexpr std::string_view fields[] = {"claim_id"};
    return fields;
  }
  if (name == "propose_identity_match") {
    static constexpr std::string_view fields[] = {"claim_id"};
    return fields;
  }
  return {};
}
inline bool is_write_tool(std::string_view name) {
  return name == "add_card_link" || name == "add_card_milestone" || name == "add_card_tag" ||
         name == "add_claim" || name == "add_resource_attribution" ||
         name == "apply_git_author_review" || name == "attach_card_resource" ||
         name == "confirm_git_author" || name == "create_card" || name == "create_identity" ||
         name == "create_resource" || name == "create_translation" ||
         name == "decide_identity_match" || name == "delete_project_trash_item" ||
         name == "delete_resource" || name == "detach_card_resource" ||
         name == "keep_both_card_versions" || name == "move_card" ||
         name == "propose_identity_match" || name == "remove_card_link" ||
         name == "remove_card_milestone" || name == "remove_card_tag" || name == "restore_card" ||
         name == "restore_card_history_snapshot" || name == "restore_resource_history_snapshot" ||
         name == "set_preferred_name" || name == "trash_card" || name == "update_card" ||
         name == "update_card_milestone" || name == "update_resource" || name == "withdraw_claim";
}
inline bool requires_full_project_access(std::string_view name) {
  (void)name;
  return name == "delete_project_trash_item" || name == "delete_resource" ||
         name == "restore_card_history_snapshot" || name == "restore_resource_history_snapshot";
}
inline std::span<const std::string_view> full_project_arguments(std::string_view name) {
  (void)name;
  if (name == "trash_card") {
    static constexpr std::string_view fields[] = {"children"};
    return fields;
  }
  return {};
}
// Authorization must throw on denial. Domain errors propagate to the protocol adapter.
inline nlohmann::json invoke_tool(
    holder_context& context,
    std::string_view tool_name,
    const nlohmann::json& arguments,
    std::string_view default_project,
    const std::function<void(std::string_view)>& authorize_project,
    bool allow_writes = false,
    bool full_project_access = false
) {
  using namespace contract_json;
  if (!arguments.is_object()) throw std::invalid_argument("tool arguments must be an object");
  if (tool_name == "add_card_link") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "link")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("link")) throw std::invalid_argument("link is required");
    auto link = codec<holder::contract::NewLink>::decode(arguments.at("link"));
    authorize_project(project_id);
    if (link.target_project_id && *link.target_project_id != project_id)
      throw std::invalid_argument("MCP links must stay inside the authorized project");
    return json{
        {"data",
         encode(holder::contract::add_card_link(
             context,
             std::move(project_id),
             std::move(card_id),
             link
         ))}
    };
  }
  if (tool_name == "add_card_milestone") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "milestone")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("milestone")) throw std::invalid_argument("milestone is required");
    auto milestone = codec<holder::contract::NewMilestone>::decode(arguments.at("milestone"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::add_card_milestone(
             context,
             std::move(project_id),
             std::move(card_id),
             milestone
         ))}
    };
  }
  if (tool_name == "add_card_tag") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "tag")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("tag")) throw std::invalid_argument("tag is required");
    auto tag = check_text(
        decode_field<std::string>(arguments.at("tag"), "tag"),
        "tag",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::add_card_tag(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(tag)
         ))}
    };
  }
  if (tool_name == "add_claim") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "claim")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("claim")) throw std::invalid_argument("claim is required");
    auto claim = codec<holder::contract::NewClaim>::decode(arguments.at("claim"));
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::add_claim(context, std::move(project_id), claim))}
    };
  }
  if (tool_name == "add_resource_attribution") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "attribution")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("attribution")) throw std::invalid_argument("attribution is required");
    auto attribution = codec<holder::contract::NewResourceAttribution>::decode(
        arguments.at("attribution")
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::add_resource_attribution(
             context,
             std::move(project_id),
             std::move(resource_id),
             attribution
         ))}
    };
  }
  if (tool_name == "apply_git_author_review") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "review")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("review")) throw std::invalid_argument("review is required");
    auto review = codec<holder::contract::GitAuthorReview>::decode(arguments.at("review"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::apply_git_author_review(context, std::move(project_id), review))}
    };
  }
  if (tool_name == "attach_card_resource") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::attach_card_resource(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(resource_id)
         ))}
    };
  }
  if (tool_name == "compare_card_history") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "to_oid" &&
          it.key() != "from_oid" && it.key() != "mode")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("to_oid")) throw std::invalid_argument("to_oid is required");
    auto to_oid =
        check_text(decode_field<std::string>(arguments.at("to_oid"), "to_oid"), "to_oid", 8, 40);
    std::optional<std::string> from_oid;
    if (const auto value = arguments.find("from_oid");
        value != arguments.end() && !value->is_null())
      from_oid = check_text(decode_field<std::string>(*value, "from_oid"), "from_oid", 8, 40);
    auto mode = decode_field<holder::contract::CompareCardHistoryMode>(
        arguments.value("mode", json("since")),
        "mode"
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::compare_card_history(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(to_oid),
             std::move(from_oid),
             mode
         ))}
    };
  }
  if (tool_name == "confirm_git_author") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "confirmation")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("confirmation"))
      throw std::invalid_argument("confirmation is required");
    auto confirmation = codec<holder::contract::GitAuthorConfirmation>::decode(
        arguments.at("confirmation")
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::confirm_git_author(context, std::move(project_id), confirmation))}
    };
  }
  if (tool_name == "create_card") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card")) throw std::invalid_argument("card is required");
    auto card = codec<holder::contract::NewCard>::decode(arguments.at("card"));
    authorize_project(project_id);
    return json{
        {"data", encode(holder::contract::create_card(context, std::move(project_id), card))}
    };
  }
  if (tool_name == "create_identity") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id") throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::create_identity(context, std::move(project_id)))}
    };
  }
  if (tool_name == "create_resource") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource")) throw std::invalid_argument("resource is required");
    auto resource = codec<holder::contract::NewResource>::decode(arguments.at("resource"));
    authorize_project(project_id);
    if (resource.resource_id)
      throw std::invalid_argument("Holder assigns the resource ID for this MCP tool");
    return json{
        {"data", encode(holder::contract::create_resource(context, std::move(project_id), resource))
        }
    };
  }
  if (tool_name == "create_translation") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "translation")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("translation")) throw std::invalid_argument("translation is required");
    auto translation = codec<holder::contract::NewTranslation>::decode(arguments.at("translation"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::create_translation(context, std::move(project_id), translation))}
    };
  }
  if (tool_name == "decide_identity_match") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "claim_id" && it.key() != "review")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("claim_id")) throw std::invalid_argument("claim_id is required");
    auto claim_id = check_text(
        decode_field<std::string>(arguments.at("claim_id"), "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("review")) throw std::invalid_argument("review is required");
    auto review = codec<holder::contract::IdentityMatchReview>::decode(arguments.at("review"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::decide_identity_match(
             context,
             std::move(project_id),
             std::move(claim_id),
             review
         ))}
    };
  }
  if (tool_name == "delete_project_trash_item") {
    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("id")) throw std::invalid_argument("id is required");
    auto id = check_text(
        decode_field<std::string>(arguments.at("id"), "id"),
        "id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::delete_project_trash_item(
             context,
             std::move(project_id),
             holder::contract::DeleteProjectTrashItemType::Card,
             std::move(id)
         ))}
    };
  }
  if (tool_name == "delete_resource") {
    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::delete_resource(
             context,
             std::move(project_id),
             std::move(resource_id)
         ))}
    };
  }
  if (tool_name == "detach_card_resource") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::detach_card_resource(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(resource_id)
         ))}
    };
  }
  if (tool_name == "extract_keyphrases") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto request = codec<holder::contract::KeyphraseRequest>::decode(arguments.at("request"));
    return json{{"data", encode(holder::contract::extract_keyphrases(request))}};
  }
  if (tool_name == "find_similar_cards") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::SimilarCardsRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::find_similar_cards(context, request))}};
  }
  if (tool_name == "get_calendar") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "first_day" && it.key() != "last_day" &&
          it.key() != "time_zone" && it.key() != "include_cards")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("first_day")) throw std::invalid_argument("first_day is required");
    auto first_day = check_text(
        decode_field<std::string>(arguments.at("first_day"), "first_day"),
        "first_day",
        10,
        10
    );
    if (!arguments.contains("last_day")) throw std::invalid_argument("last_day is required");
    auto last_day = check_text(
        decode_field<std::string>(arguments.at("last_day"), "last_day"),
        "last_day",
        10,
        10
    );
    std::optional<std::string> time_zone;
    if (const auto value = arguments.find("time_zone");
        value != arguments.end() && !value->is_null())
      time_zone = check_text(
          decode_field<std::string>(*value, "time_zone"),
          "time_zone",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto include_cards =
        decode_field<bool>(arguments.value("include_cards", json(true)), "include_cards");
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_calendar(
             context,
             std::move(project_id),
             std::move(first_day),
             std::move(last_day),
             std::move(time_zone),
             include_cards
         ))}
    };
  }
  if (tool_name == "get_card") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_card(context, std::move(project_id), std::move(card_id)))}
    };
  }
  if (tool_name == "get_card_breadcrumbs") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_card_breadcrumbs(
             context,
             std::move(project_id),
             std::move(card_id)
         ))}
    };
  }
  if (tool_name == "get_card_history_snapshot") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "oid")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("oid")) throw std::invalid_argument("oid is required");
    auto oid = check_text(decode_field<std::string>(arguments.at("oid"), "oid"), "oid", 8, 40);
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_card_history_snapshot(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(oid)
         ))}
    };
  }
  if (tool_name == "get_card_keyphrases") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::CardKeyphrasesRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::get_card_keyphrases(context, request))}};
  }
  if (tool_name == "get_card_metadata") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(
             holder::contract::get_card_metadata(context, std::move(project_id), std::move(card_id))
         )}
    };
  }
  if (tool_name == "get_card_neighbours") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_card_neighbours(
             context,
             std::move(project_id),
             std::move(card_id)
         ))}
    };
  }
  if (tool_name == "get_claim") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "claim_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("claim_id")) throw std::invalid_argument("claim_id is required");
    auto claim_id = check_text(
        decode_field<std::string>(arguments.at("claim_id"), "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_claim(context, std::move(project_id), std::move(claim_id)))}
    };
  }
  if (tool_name == "get_extraction_ocr") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_extraction_ocr(
             context,
             std::move(project_id),
             std::move(resource_id)
         ))}
    };
  }
  if (tool_name == "get_identity") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(
             holder::contract::get_identity(context, std::move(project_id), std::move(identity_id))
         )}
    };
  }
  if (tool_name == "get_identity_briefing") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "since" &&
          it.key() != "as_of" && it.key() != "until" && it.key() != "viewer_id" &&
          it.key() != "limit")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("since")) throw std::invalid_argument("since is required");
    auto since =
        check_text(decode_field<std::string>(arguments.at("since"), "since"), "since", 20, 25);
    if (!arguments.contains("as_of")) throw std::invalid_argument("as_of is required");
    auto as_of =
        check_text(decode_field<std::string>(arguments.at("as_of"), "as_of"), "as_of", 20, 25);
    if (!arguments.contains("until")) throw std::invalid_argument("until is required");
    auto until =
        check_text(decode_field<std::string>(arguments.at("until"), "until"), "until", 20, 25);
    std::optional<std::string> viewer_id;
    if (const auto value = arguments.find("viewer_id");
        value != arguments.end() && !value->is_null())
      viewer_id = check_text(
          decode_field<std::string>(*value, "viewer_id"),
          "viewer_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(5)), "limit"),
        "limit",
        1,
        20
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_identity_briefing(
             context,
             std::move(project_id),
             std::move(identity_id),
             std::move(since),
             std::move(as_of),
             std::move(until),
             std::move(viewer_id),
             limit
         ))}
    };
  }
  if (tool_name == "get_identity_group") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_identity_group(
             context,
             std::move(project_id),
             std::move(identity_id)
         ))}
    };
  }
  if (tool_name == "get_resource") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(
             holder::contract::get_resource(context, std::move(project_id), std::move(resource_id))
         )}
    };
  }
  if (tool_name == "get_resource_history_snapshot") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "oid")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("oid")) throw std::invalid_argument("oid is required");
    auto oid = check_text(decode_field<std::string>(arguments.at("oid"), "oid"), "oid", 8, 40);
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_resource_history_snapshot(
             context,
             std::move(project_id),
             std::move(resource_id),
             std::move(oid)
         ))}
    };
  }
  if (tool_name == "get_term_statistics") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::TermStatisticsRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::get_term_statistics(context, request))}};
  }
  if (tool_name == "get_translation") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::get_translation(
             context,
             std::move(project_id),
             std::move(resource_id)
         ))}
    };
  }
  if (tool_name == "keep_both_card_versions") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "version")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("version")) throw std::invalid_argument("version is required");
    auto version = codec<holder::contract::CardVersionToKeep>::decode(arguments.at("version"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::keep_both_card_versions(
             context,
             std::move(project_id),
             std::move(card_id),
             version
         ))}
    };
  }
  if (tool_name == "list_asset_extractions") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "asset_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("asset_id")) throw std::invalid_argument("asset_id is required");
    auto asset_id = check_text(
        decode_field<std::string>(arguments.at("asset_id"), "asset_id"),
        "asset_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_asset_extractions(
             context,
             std::move(project_id),
             std::move(asset_id)
         ))}
    };
  }
  if (tool_name == "list_card_attachments") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_card_attachments(
             context,
             std::move(project_id),
             std::move(card_id)
         ))}
    };
  }
  if (tool_name == "list_card_backlinks") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    auto links = holder::contract::list_card_backlinks(
        context,
        project_id,
        std::move(card_id),
        holder::contract::ListCardBacklinksScope::Local,
        false
    );
    std::erase_if(links, [&project_id](const auto& link) {
      return link.source_project_id != project_id || link.target_project_id != project_id;
    });
    return json{{"data", encode(links)}};
  }
  if (tool_name == "list_card_history") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        50
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_card_history(
             context,
             std::move(project_id),
             std::move(card_id),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_card_links") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    auto links = holder::contract::list_card_links(context, project_id, std::move(card_id), false);
    std::erase_if(links, [&project_id](const auto& link) {
      return link.source_project_id != project_id || link.target_project_id != project_id;
    });
    return json{{"data", encode(links)}};
  }
  if (tool_name == "list_card_milestones") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_card_milestones(
             context,
             std::move(project_id),
             std::move(card_id)
         ))}
    };
  }
  if (tool_name == "list_card_reference_candidates") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::CardReferenceCandidatesRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::list_card_reference_candidates(context, request))}
    };
  }
  if (tool_name == "list_card_resources") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_card_resources(
             context,
             std::move(project_id),
             std::move(card_id)
         ))}
    };
  }
  if (tool_name == "list_cards") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "parent" && it.key() != "tag" &&
          it.key() != "order" && it.key() != "limit" && it.key() != "cursor" &&
          it.key() != "include_child_count" && it.key() != "card_type")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<holder::contract::ListCardsParent> parent;
    if (const auto value = arguments.find("parent");
        value != arguments.end() && !value->is_null()) {
      auto text = decode_field<std::string>(*value, "parent");
      if (text == "roots")
        parent = holder::contract::ListCardsParent{holder::contract::ListCardsParentRoots{}};
      else
        parent = holder::contract::ListCardsParent{check_text(
            decode_field<std::string>(*value, "parent"),
            "parent",
            1,
            std::numeric_limits<std::size_t>::max()
        )};
    }
    std::optional<std::string> tag;
    if (const auto value = arguments.find("tag"); value != arguments.end() && !value->is_null())
      tag = check_text(
          decode_field<std::string>(*value, "tag"),
          "tag",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto order = decode_field<holder::contract::ListCardsOrder>(
        arguments.value("order", json("card_id_asc")),
        "order"
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(50)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(decode_field<std::string>(*value, "cursor"), "cursor", 1, 8192);
    auto include_child_count = decode_field<bool>(
        arguments.value("include_child_count", json(false)),
        "include_child_count"
    );
    std::optional<holder::contract::ListCardsCardType> card_type;
    if (const auto value = arguments.find("card_type");
        value != arguments.end() && !value->is_null())
      card_type = decode_field<holder::contract::ListCardsCardType>(*value, "card_type");
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_cards(
             context,
             std::move(project_id),
             std::move(parent),
             std::move(tag),
             order,
             limit,
             std::move(cursor),
             false,
             include_child_count,
             card_type
         ))}
    };
  }
  if (tool_name == "list_claims") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "object_type" && it.key() != "object_id" &&
          it.key() != "scope" && it.key() != "limit" && it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("object_type")) throw std::invalid_argument("object_type is required");
    auto object_type = decode_field<holder::contract::ListClaimsObjectType>(
        arguments.at("object_type"),
        "object_type"
    );
    if (!arguments.contains("object_id")) throw std::invalid_argument("object_id is required");
    auto object_id = check_text(
        decode_field<std::string>(arguments.at("object_id"), "object_id"),
        "object_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto scope = decode_field<holder::contract::ListClaimsScope>(
        arguments.value("scope", json("about")),
        "scope"
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_claims(
             context,
             std::move(project_id),
             object_type,
             std::move(object_id),
             scope,
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_contributor_accounts") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "as_of" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("as_of")) throw std::invalid_argument("as_of is required");
    auto as_of = decode_field<long long>(arguments.at("as_of"), "as_of");
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_contributor_accounts(
             context,
             std::move(project_id),
             as_of,
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_extraction_translations") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "extraction_id" && it.key() != "target_language")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("extraction_id"))
      throw std::invalid_argument("extraction_id is required");
    auto extraction_id = check_text(
        decode_field<std::string>(arguments.at("extraction_id"), "extraction_id"),
        "extraction_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("target_language"))
      throw std::invalid_argument("target_language is required");
    auto target_language = check_text(
        decode_field<std::string>(arguments.at("target_language"), "target_language"),
        "target_language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_extraction_translations(
             context,
             std::move(project_id),
             std::move(extraction_id),
             std::move(target_language)
         ))}
    };
  }
  if (tool_name == "list_git_author_claims") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<std::string> identity_id;
    if (const auto value = arguments.find("identity_id");
        value != arguments.end() && !value->is_null())
      identity_id = check_text(
          decode_field<std::string>(*value, "identity_id"),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_git_author_claims(
             context,
             std::move(project_id),
             std::move(identity_id),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_git_authors") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "limit" && it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(50)), "limit"),
        "limit",
        1,
        50
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_git_authors(
             context,
             std::move(project_id),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_git_contributors") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "limit" && it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(200)), "limit"),
        "limit",
        1,
        200
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_git_contributors(
             context,
             std::move(project_id),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_identities") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "name" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<std::string> name;
    if (const auto value = arguments.find("name"); value != arguments.end() && !value->is_null())
      name = check_text(
          decode_field<std::string>(*value, "name"),
          "name",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_identities(
             context,
             std::move(project_id),
             std::move(name),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_identity_attributions") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "role" &&
          it.key() != "limit" && it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<holder::contract::ListIdentityAttributionsRole> role;
    if (const auto value = arguments.find("role"); value != arguments.end() && !value->is_null())
      role = decode_field<holder::contract::ListIdentityAttributionsRole>(*value, "role");
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_identity_attributions(
             context,
             std::move(project_id),
             std::move(identity_id),
             role,
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_identity_backlinks") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    auto links = holder::contract::list_identity_backlinks(
        context,
        project_id,
        std::move(identity_id),
        false
    );
    std::erase_if(links, [&project_id](const auto& link) {
      return link.source_project_id != project_id || link.target_project_id != project_id;
    });
    return json{{"data", encode(links)}};
  }
  if (tool_name == "list_identity_milestones") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "role" &&
          it.key() != "counterpart_id" && it.key() != "outcome" && it.key() != "kind" &&
          it.key() != "date_role" && it.key() != "first_day" && it.key() != "last_day" &&
          it.key() != "first_instant" && it.key() != "last_instant" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto role = decode_field<holder::contract::ListIdentityMilestonesRole>(
        arguments.value("role", json("any")),
        "role"
    );
    std::optional<std::string> counterpart_id;
    if (const auto value = arguments.find("counterpart_id");
        value != arguments.end() && !value->is_null())
      counterpart_id = check_text(
          decode_field<std::string>(*value, "counterpart_id"),
          "counterpart_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    auto outcome = decode_field<holder::contract::ListIdentityMilestonesOutcome>(
        arguments.value("outcome", json("any")),
        "outcome"
    );
    std::optional<std::string> kind;
    if (const auto value = arguments.find("kind"); value != arguments.end() && !value->is_null())
      kind = check_text(
          decode_field<std::string>(*value, "kind"),
          "kind",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    std::optional<std::string> date_role;
    if (const auto value = arguments.find("date_role");
        value != arguments.end() && !value->is_null())
      date_role = check_text(
          decode_field<std::string>(*value, "date_role"),
          "date_role",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    std::optional<std::string> first_day;
    if (const auto value = arguments.find("first_day");
        value != arguments.end() && !value->is_null())
      first_day = check_text(decode_field<std::string>(*value, "first_day"), "first_day", 10, 10);
    std::optional<std::string> last_day;
    if (const auto value = arguments.find("last_day");
        value != arguments.end() && !value->is_null())
      last_day = check_text(decode_field<std::string>(*value, "last_day"), "last_day", 10, 10);
    std::optional<long long> first_instant;
    if (const auto value = arguments.find("first_instant");
        value != arguments.end() && !value->is_null())
      first_instant = decode_field<long long>(*value, "first_instant");
    std::optional<long long> last_instant;
    if (const auto value = arguments.find("last_instant");
        value != arguments.end() && !value->is_null())
      last_instant = decode_field<long long>(*value, "last_instant");
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_identity_milestones(
             context,
             std::move(project_id),
             std::move(identity_id),
             role,
             std::move(counterpart_id),
             outcome,
             std::move(kind),
             std::move(date_role),
             std::move(first_day),
             std::move(last_day),
             first_instant,
             last_instant,
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_milestones_by_day") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "first_day" && it.key() != "last_day" &&
          it.key() != "role")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("first_day")) throw std::invalid_argument("first_day is required");
    auto first_day = check_text(
        decode_field<std::string>(arguments.at("first_day"), "first_day"),
        "first_day",
        10,
        10
    );
    if (!arguments.contains("last_day")) throw std::invalid_argument("last_day is required");
    auto last_day = check_text(
        decode_field<std::string>(arguments.at("last_day"), "last_day"),
        "last_day",
        10,
        10
    );
    std::optional<std::string> role;
    if (const auto value = arguments.find("role"); value != arguments.end() && !value->is_null())
      role = check_text(
          decode_field<std::string>(*value, "role"),
          "role",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_milestones_by_day(
             context,
             std::move(project_id),
             std::move(first_day),
             std::move(last_day),
             std::move(role)
         ))}
    };
  }
  if (tool_name == "list_milestones_by_instant") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "first_instant" && it.key() != "last_instant" &&
          it.key() != "role")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("first_instant"))
      throw std::invalid_argument("first_instant is required");
    auto first_instant = decode_field<long long>(arguments.at("first_instant"), "first_instant");
    if (!arguments.contains("last_instant"))
      throw std::invalid_argument("last_instant is required");
    auto last_instant = decode_field<long long>(arguments.at("last_instant"), "last_instant");
    std::optional<std::string> role;
    if (const auto value = arguments.find("role"); value != arguments.end() && !value->is_null())
      role = check_text(
          decode_field<std::string>(*value, "role"),
          "role",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_milestones_by_instant(
             context,
             std::move(project_id),
             first_instant,
             last_instant,
             std::move(role)
         ))}
    };
  }
  if (tool_name == "list_project_history") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "limit" && it.key() != "cursor" &&
          it.key() != "kind")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        50
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    std::optional<holder::contract::ListProjectHistoryKind> kind;
    if (const auto value = arguments.find("kind"); value != arguments.end() && !value->is_null())
      kind = decode_field<holder::contract::ListProjectHistoryKind>(*value, "kind");
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_project_history(
             context,
             std::move(project_id),
             limit,
             std::move(cursor),
             kind
         ))}
    };
  }
  if (tool_name == "list_project_tags") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id") throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data", encode(holder::contract::list_project_tags(context, std::move(project_id)))}
    };
  }
  if (tool_name == "list_resource_attributions") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "role" &&
          it.key() != "limit" && it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<holder::contract::ListResourceAttributionsRole> role;
    if (const auto value = arguments.find("role"); value != arguments.end() && !value->is_null())
      role = decode_field<holder::contract::ListResourceAttributionsRole>(*value, "role");
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(100)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_resource_attributions(
             context,
             std::move(project_id),
             std::move(resource_id),
             role,
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_resource_backlinks") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    auto links = holder::contract::list_resource_backlinks(
        context,
        project_id,
        std::move(resource_id),
        false
    );
    std::erase_if(links, [&project_id](const auto& link) {
      return link.source_project_id != project_id || link.target_project_id != project_id;
    });
    return json{{"data", encode(links)}};
  }
  if (tool_name == "list_resource_history") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        50
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(
          decode_field<std::string>(*value, "cursor"),
          "cursor",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::list_resource_history(
             context,
             std::move(project_id),
             std::move(resource_id),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "list_resources") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id") throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::list_resources(context, std::move(project_id)))}};
  }
  if (tool_name == "list_trash") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id") throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data", encode(holder::contract::list_trash(context, std::move(project_id), "card"))}
    };
  }
  if (tool_name == "move_card") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "move")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("move")) throw std::invalid_argument("move is required");
    auto move = codec<holder::contract::CardMove>::decode(arguments.at("move"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(
             holder::contract::move_card(context, std::move(project_id), std::move(card_id), move)
         )}
    };
  }
  if (tool_name == "propose_identity_match") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "proposal")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("proposal")) throw std::invalid_argument("proposal is required");
    auto proposal = codec<holder::contract::IdentityMatchProposal>::decode(arguments.at("proposal")
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::propose_identity_match(
             context,
             std::move(project_id),
             std::move(identity_id),
             proposal
         ))}
    };
  }
  if (tool_name == "remove_card_link") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "target_type" &&
          it.key() != "target_id" && it.key() != "kind" && it.key() != "target_project_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("target_type")) throw std::invalid_argument("target_type is required");
    auto target_type = decode_field<holder::contract::RemoveCardLinkTargetType>(
        arguments.at("target_type"),
        "target_type"
    );
    if (!arguments.contains("target_id")) throw std::invalid_argument("target_id is required");
    auto target_id = check_text(
        decode_field<std::string>(arguments.at("target_id"), "target_id"),
        "target_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto kind = check_text(
        decode_field<std::string>(arguments.value("kind", json("ref")), "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    std::optional<std::string> target_project_id;
    if (const auto value = arguments.find("target_project_id");
        value != arguments.end() && !value->is_null())
      target_project_id = check_text(
          decode_field<std::string>(*value, "target_project_id"),
          "target_project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    authorize_project(project_id);
    if (target_project_id && *target_project_id != project_id)
      throw std::invalid_argument("MCP links must stay inside the authorized project");
    auto links = holder::contract::remove_card_link(
        context,
        project_id,
        std::move(card_id),
        target_type,
        std::move(target_id),
        std::move(kind),
        std::move(target_project_id)
    );
    std::erase_if(links, [&project_id](const auto& link) {
      return link.source_project_id != project_id || link.target_project_id != project_id;
    });
    return json{{"data", encode(links)}};
  }
  if (tool_name == "remove_card_milestone") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "milestone_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("milestone_id"))
      throw std::invalid_argument("milestone_id is required");
    auto milestone_id = check_text(
        decode_field<std::string>(arguments.at("milestone_id"), "milestone_id"),
        "milestone_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::remove_card_milestone(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(milestone_id)
         ))}
    };
  }
  if (tool_name == "remove_card_tag") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "tag")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("tag")) throw std::invalid_argument("tag is required");
    auto tag = check_text(
        decode_field<std::string>(arguments.at("tag"), "tag"),
        "tag",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::remove_card_tag(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(tag)
         ))}
    };
  }
  if (tool_name == "resolve_card_reference") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::CardReferenceResolveRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::resolve_card_reference(context, request))}};
  }
  if (tool_name == "resolve_git_author") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "name" && it.key() != "email" &&
          it.key() != "authored_at")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("name")) throw std::invalid_argument("name is required");
    auto name = check_text(
        decode_field<std::string>(arguments.at("name"), "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("email")) throw std::invalid_argument("email is required");
    auto email = check_text(
        decode_field<std::string>(arguments.at("email"), "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("authored_at")) throw std::invalid_argument("authored_at is required");
    auto authored_at = decode_field<long long>(arguments.at("authored_at"), "authored_at");
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::resolve_git_author(
             context,
             std::move(project_id),
             std::move(name),
             std::move(email),
             authored_at
         ))}
    };
  }
  if (tool_name == "restore_card") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::restore_card(context, std::move(project_id), std::move(card_id)))}
    };
  }
  if (tool_name == "restore_card_history_snapshot") {
    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "oid")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("oid")) throw std::invalid_argument("oid is required");
    auto oid = check_text(decode_field<std::string>(arguments.at("oid"), "oid"), "oid", 8, 40);
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::restore_card_history_snapshot(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(oid)
         ))}
    };
  }
  if (tool_name == "restore_resource_history_snapshot") {
    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "oid")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("oid")) throw std::invalid_argument("oid is required");
    auto oid = check_text(decode_field<std::string>(arguments.at("oid"), "oid"), "oid", 8, 40);
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::restore_resource_history_snapshot(
             context,
             std::move(project_id),
             std::move(resource_id),
             std::move(oid)
         ))}
    };
  }
  if (tool_name == "search_ai_messages") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "q" && it.key() != "limit" &&
          it.key() != "offset")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("q")) throw std::invalid_argument("q is required");
    auto q = check_text(
        decode_field<std::string>(arguments.at("q"), "q"),
        "q",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        100
    );
    auto offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("offset", json(0)), "offset"),
        "offset",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::search_ai_messages(
             context,
             std::move(project_id),
             std::move(q),
             limit,
             offset
         ))}
    };
  }
  if (tool_name == "search_cards") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "q" && it.key() != "limit" &&
          it.key() != "offset")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("q")) throw std::invalid_argument("q is required");
    auto q = check_text(
        decode_field<std::string>(arguments.at("q"), "q"),
        "q",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        100
    );
    auto offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("offset", json(0)), "offset"),
        "offset",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::
                    search_cards(context, std::move(project_id), std::move(q), limit, offset))}
    };
  }
  if (tool_name == "search_identities") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "q" && it.key() != "limit" &&
          it.key() != "cursor")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("q")) throw std::invalid_argument("q is required");
    auto q = check_text(decode_field<std::string>(arguments.at("q"), "q"), "q", 1, 256);
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        100
    );
    std::optional<std::string> cursor;
    if (const auto value = arguments.find("cursor"); value != arguments.end() && !value->is_null())
      cursor = check_text(decode_field<std::string>(*value, "cursor"), "cursor", 1, 8192);
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::search_identities(
             context,
             std::move(project_id),
             std::move(q),
             limit,
             std::move(cursor)
         ))}
    };
  }
  if (tool_name == "search_pdf_pages") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "q" && it.key() != "limit" &&
          it.key() != "offset")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("q")) throw std::invalid_argument("q is required");
    auto q = check_text(
        decode_field<std::string>(arguments.at("q"), "q"),
        "q",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
    auto offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("offset", json(0)), "offset"),
        "offset",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::
                    search_pdf_pages(context, std::move(project_id), std::move(q), limit, offset))}
    };
  }
  if (tool_name == "search_resources") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "q" && it.key() != "limit" &&
          it.key() != "offset")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("q")) throw std::invalid_argument("q is required");
    auto q = check_text(
        decode_field<std::string>(arguments.at("q"), "q"),
        "q",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto limit = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("limit", json(20)), "limit"),
        "limit",
        1,
        100
    );
    auto offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(arguments.value("offset", json(0)), "offset"),
        "offset",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::
                    search_resources(context, std::move(project_id), std::move(q), limit, offset))}
    };
  }
  if (tool_name == "segment") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto request = codec<holder::contract::SegmentRequest>::decode(arguments.at("request"));
    return json{{"data", encode(holder::contract::segment(request))}};
  }
  if (tool_name == "set_preferred_name") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "choice")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("identity_id")) throw std::invalid_argument("identity_id is required");
    auto identity_id = check_text(
        decode_field<std::string>(arguments.at("identity_id"), "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("choice")) throw std::invalid_argument("choice is required");
    auto choice = codec<holder::contract::PreferredName>::decode(arguments.at("choice"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::set_preferred_name(
             context,
             std::move(project_id),
             std::move(identity_id),
             choice
         ))}
    };
  }
  if (tool_name == "suggest_card_connections") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto scoped_body = arguments.at("request");
    if (scoped_body.is_object() && !scoped_body.contains("project_id"))
      scoped_body["project_id"] = default_project;
    auto request = codec<holder::contract::CardConnectionsRequest>::decode(scoped_body);
    const auto& project_id = request.project_id;
    authorize_project(project_id);
    return json{{"data", encode(holder::contract::suggest_card_connections(context, request))}};
  }
  if (tool_name == "tokenize") {
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "request") throw std::invalid_argument("unknown tool argument");
    }
    if (!arguments.contains("request")) throw std::invalid_argument("request is required");
    auto request = codec<holder::contract::TokenizeRequest>::decode(arguments.at("request"));
    return json{{"data", encode(holder::contract::tokenize(request))}};
  }
  if (tool_name == "trash_card") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    if (!full_project_access && arguments.contains("children"))
      throw std::invalid_argument("Full MCP project access is required for this argument");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "children")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    auto children = decode_field<holder::contract::TrashCardChildren>(
        arguments.value("children", json("promote")),
        "children"
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::trash_card(
             context,
             std::move(project_id),
             std::move(card_id),
             children
         ))}
    };
  }
  if (tool_name == "update_card") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "update")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("update")) throw std::invalid_argument("update is required");
    auto update = codec<holder::contract::CardUpdate>::decode(arguments.at("update"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::update_card(
             context,
             std::move(project_id),
             std::move(card_id),
             update
         ))}
    };
  }
  if (tool_name == "update_card_milestone") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "milestone_id" &&
          it.key() != "update")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("card_id")) throw std::invalid_argument("card_id is required");
    auto card_id = check_text(
        decode_field<std::string>(arguments.at("card_id"), "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("milestone_id"))
      throw std::invalid_argument("milestone_id is required");
    auto milestone_id = check_text(
        decode_field<std::string>(arguments.at("milestone_id"), "milestone_id"),
        "milestone_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("update")) throw std::invalid_argument("update is required");
    auto update = codec<holder::contract::MilestoneUpdate>::decode(arguments.at("update"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::update_card_milestone(
             context,
             std::move(project_id),
             std::move(card_id),
             std::move(milestone_id),
             update
         ))}
    };
  }
  if (tool_name == "update_resource") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "resource_id" && it.key() != "update")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("resource_id")) throw std::invalid_argument("resource_id is required");
    auto resource_id = check_text(
        decode_field<std::string>(arguments.at("resource_id"), "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("update")) throw std::invalid_argument("update is required");
    auto update = codec<holder::contract::ResourceUpdate>::decode(arguments.at("update"));
    authorize_project(project_id);
    return json{
        {"data",
         encode(holder::contract::update_resource(
             context,
             std::move(project_id),
             std::move(resource_id),
             update
         ))}
    };
  }
  if (tool_name == "withdraw_claim") {
    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
      if (it.key() != "project_id" && it.key() != "claim_id")
        throw std::invalid_argument("unknown tool argument");
    }
    auto project_id = check_text(
        decode_field<std::string>(
            arguments.value("project_id", json(default_project)),
            "project_id"
        ),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    if (!arguments.contains("claim_id")) throw std::invalid_argument("claim_id is required");
    auto claim_id = check_text(
        decode_field<std::string>(arguments.at("claim_id"), "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
    authorize_project(project_id);
    return json{
        {"data",
         encode(
             holder::contract::withdraw_claim(context, std::move(project_id), std::move(claim_id))
         )}
    };
  }
  throw std::invalid_argument("unknown MCP tool");
}
} // namespace holder::api::mcp
