#include "api/CardCatchUp.h"

#include "ai/TitleText.h"
#include "api/generated/ContractJson.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/CardTypes.h"
#include "model/MilestoneDate.h"
#include "resource/ResourceRepo.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <tuple>
#include <utility>

namespace holder::api {
namespace {

using contract::CardMetadata;
using nlohmann::json;
constexpr int limit = 5;

struct Section {
  json items = json::array();
  bool more = false;
};

void add_text(json& item, const char* key, const std::string& value, std::size_t bytes) {
  const auto text = ai::title_text::utf8_prefix(value, bytes);
  item[key] = text;
  if (text.size() < value.size()) item["truncated"] = true;
}

Section history(holder_context& core, const CardMetadata& source) {
  // Even a history summary can contain a line from an old version of the card.
  const auto page = contract::list_card_history(core, source.project_id, source.card_id, limit, {});
  Section result;
  result.more = page.scan_limited || page.next_cursor.has_value();
  for (const auto& entry : page.entries) {
    result.items.push_back(
        {{"change", entry.is_merge ? "merged" : entry.kind},
         {"saved_at", model::milestone_datetime_utc(entry.ended_at)}}
    );
  }
  return result;
}

Section milestones(holder_context& core, const CardMetadata& source) {
  auto records = contract::list_card_milestones(core, source.project_id, source.card_id);
  // Preserve undated open work even when there are many newer completed tasks.
  const auto end = std::ranges::next(records.begin(), limit, records.end());
  std::ranges::partial_sort(records, end, std::greater{}, [](const auto& record) {
    constexpr auto open = contract::MilestoneResolutionOutcome::Outstanding;
    return std::tuple(
        record.resolution.outcome == open,
        record.updated_at,
        std::string_view(record.milestone_id)
    );
  });
  Section result;
  for (const auto& record : records) {
    if (result.items.size() == limit) {
      result.more = true;
      break;
    }
    json item{
        {"outcome", contract_json::encode(record.resolution.outcome)},
        {"dates", json::array()}
    };
    if (record.kind) add_text(item, "kind", *record.kind, 64);
    if (record.description) add_text(item, "description", *record.description, 384);
    for (const auto& date : record.dates) {
      if (date.role != "due" && date.role != "start" && date.role != "end" &&
          date.role != "occurred" && date.role != "resolved") {
        item["truncated"] = true;
        continue;
      }
      if (item["dates"].size() == limit) {
        item["truncated"] = true;
        break;
      }
      item["dates"].push_back(contract_json::encode(date));
    }
    result.items.push_back(std::move(item));
  }
  return result;
}

Section attachments(holder_context& core, const CardMetadata& source) {
  Section result;
  // Page the same index as list_card_resources without loading every asset bundle.
  const resource::ResourceRepo resources(core.db);
  for (const auto& resource :
       resources.list_for_card(source.project_id, source.card_id, limit + 1, 0)) {
    if (result.items.size() == limit) {
      result.more = true;
      break;
    }
    json item;
    add_text(item, "label", resource.label, 160);
    add_text(item, "type", resource.type, 64);
    result.items.push_back(std::move(item));
  }
  return result;
}

Section related_cards(holder_context& core, const CardMetadata& source) {
  const auto& project = source.project_id;
  const auto& id = source.card_id;
  const card::CardRepo cards(core.db);
  struct Candidate {
    CardMetadata card;
    std::string_view relation;
  };
  std::vector<Candidate> candidates;
  std::set<std::string> seen{id};
  auto add = [&](const std::string& other, std::string_view relation) {
    if (!seen.insert(other).second) return;
    auto target = cards.find_by_id(project, other, model::CardScope::Live);
    if (target && card::has_trait(target->card_type, card::CardTrait::Listed))
      candidates.push_back({std::move(*target), relation});
  };
  if (source.parent_card_id) add(*source.parent_card_id, "parent");
  const auto children = contract::list_cards(
      core,
      project,
      contract::ListCardsParent{id},
      {},
      contract::ListCardsOrder::UpdatedDesc,
      limit,
      {},
      false,
      false,
      {}
  );
  for (const auto& child : children.items) {
    if (seen.insert(child.card_id).second) candidates.push_back({child, "child"});
  }

  Section result;
  result.more = children.next_cursor.has_value();
  // Inspect only one hop. A link never grants access to another project or conversation.
  auto links = [&](const std::vector<contract::Link>& rows, bool incoming) {
    const auto before = candidates.size();
    for (const auto& link : rows) {
      if (link.source_project_id != project || link.target_project_id != project ||
          link.source_type != contract::LinkSourceType::Card ||
          link.target_type != contract::LinkTargetType::Card)
        continue;
      if (candidates.size() == before + limit) {
        result.more = true;
        break;
      }
      if (incoming)
        add(link.source_id, "backlink");
      else
        add(link.target_id, "link");
    }
  };
  links(contract::list_card_links(core, project, id, false), false);
  links(
      contract::list_card_backlinks(
          core,
          project,
          id,
          contract::ListCardBacklinksScope::Local,
          false
      ),
      true
  );
  std::ranges::sort(candidates, [](const auto& a, const auto& b) {
    return std::tie(a.card.updated_at, a.card.card_id) >
           std::tie(b.card.updated_at, b.card.card_id);
  });
  for (const auto& [card, relation] : candidates) {
    if (result.items.size() == limit) {
      result.more = true;
      break;
    }
    json item{{"card_id", card.card_id}, {"relation", relation}};
    add_text(item, "title", card.title, 160);
    result.items.push_back(std::move(item));
  }
  return result;
}

} // namespace

json catch_up_card(holder_context& core, const CardMetadata& source) {
  json result{
      {"card_id", source.card_id},
      {"as_of", model::milestone_datetime_utc(support::now_epoch_seconds())},
      {"more", json::array()},
      {"unavailable", json::array()}
  };
  add_text(result, "title", source.title, 160);
  auto read = [&](const char* name, auto load) {
    try {
      auto section = load(core, source);
      result[name] = std::move(section.items);
      if (section.more) result["more"].push_back(name);
    } catch (const std::runtime_error&) {
      // Keep a missing section distinct from an empty one. Errors can include private paths.
      result["unavailable"].push_back(name);
    }
  };
  read("milestones", milestones);
  read("history", history);
  read("attachments", attachments);
  read("related", related_cards);
  return result;
}

} // namespace holder::api
