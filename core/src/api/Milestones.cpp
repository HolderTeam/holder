// The contract's milestone and calendar operations (contract/interface/milestones.py). The
// generated glue checks their arguments first; these do the work.
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CardCursor.h"
#include "api/CoreErrors.h"
#include "api/MilestonePeople.h"
#include "api/MilestoneResolution.h"

#include "card/CardRepo.h"
#include "card/MilestoneRepo.h"
#include "model/Milestone.h"
#include "model/MilestoneDate.h"
#include "platform/time_zone/TimeZones.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

Milestone to_milestone(const holder::model::Milestone& milestone) {
  Milestone out{
      milestone.milestone_id,
      milestone.project_id,
      milestone.card_id,
      {},
      milestone.kind,
      milestone.description,
      milestone.created_at,
      milestone.updated_at,
      milestone_people(milestone),
      milestone_resolution(milestone.outcome)
  };
  for (const auto& date : milestone.dates)
    out.dates.push_back({date.role, date.date, date.datetime});
  return out;
}

std::vector<Milestone> to_milestones(const std::vector<holder::model::Milestone>& milestones) {
  std::vector<Milestone> out;
  out.reserve(milestones.size());
  for (const auto& milestone : milestones)
    out.push_back(to_milestone(milestone));
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.

// The contract states a date's form in words, so core checks it.
std::vector<holder::model::MilestoneDate> checked_dates(const std::vector<MilestoneDate>& dates) {
  std::vector<holder::model::MilestoneDate> out;
  out.reserve(dates.size());
  for (const auto& date : dates) {
    holder::model::MilestoneDate value{date.role, date.date, date.datetime};
    try {
      holder::model::validate_milestone_date(value);
    } catch (const std::invalid_argument& error) {
      throw InvalidArgument(error.what());
    }
    out.push_back(std::move(value));
  }
  return out;
}

std::string checked_day(const std::string& day, const char* name) {
  try {
    holder::model::milestone_calendar_day(day);
  } catch (const std::invalid_argument&) {
    throw InvalidArgument(std::string(name) + " must be a day, YYYY-MM-DD");
  }
  return day;
}

void require_project(holder_context& context, const std::string& project_id) {
  if (!holder::project::ProjectRepo(context.db).get(project_id))
    throw NotFound("project not found: " + project_id);
}

std::vector<Milestone> card_milestones(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id
) {
  return to_milestones(holder::card::MilestoneRepo(context.db).list_for_card(project_id, card_id));
}

std::vector<Milestone> list(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id
) {
  auto store = card_store(context);
  live_card(store, project_id, card_id);
  return card_milestones(context, project_id, card_id);
}

std::vector<model::MilestonePerson> checked_people(
    holder_context& context,
    const std::string& project_id,
    const std::vector<MilestonePerson>& people
) {
  auto result = to_people(people);
  for (const auto& person : result)
    get_identity(context, project_id, person.identity_id);
  return result;
}

Milestone add(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id,
    const NewMilestone& request
) {
  holder::model::Milestone milestone;
  milestone.project_id = project_id;
  milestone.card_id = card_id;
  milestone.dates = checked_dates(request.dates);
  milestone.kind = request.kind;
  milestone.description = request.description;
  auto store = card_store(context);
  live_card(store, project_id, card_id);
  if (request.resolution) milestone.outcome = milestone_outcome(*request.resolution);
  if (request.people) milestone.people = checked_people(context, project_id, *request.people);
  return to_milestone(store.add_milestone(std::move(milestone), now_epoch_seconds()));
}

Milestone update(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id,
    const std::string& milestone_id,
    const MilestoneUpdate& request
) {
  holder::card::MilestoneUpdate change;
  if (request.dates) change.dates = checked_dates(*request.dates);
  change.has_kind = request.kind.has_value();
  change.kind = request.kind.value_or(std::nullopt);
  change.has_description = request.description.has_value();
  change.description = request.description.value_or(std::nullopt);
  auto store = card_store(context);
  live_card(store, project_id, card_id);
  if (request.resolution) change.outcome = milestone_outcome(*request.resolution);
  if (request.people) change.people = checked_people(context, project_id, *request.people);
  const auto updated =
      store.update_milestone(project_id, card_id, milestone_id, change, now_epoch_seconds());
  if (!updated) throw NotFound("milestone not found: " + milestone_id);
  return to_milestone(*updated);
}

std::vector<Milestone> remove(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id,
    const std::string& milestone_id
) {
  auto store = card_store(context);
  live_card(store, project_id, card_id);
  store.remove_milestone(project_id, card_id, milestone_id, now_epoch_seconds());
  return card_milestones(context, project_id, card_id);
}

std::optional<std::string> person_role(ListIdentityMilestonesRole role) {
  switch (role) {
  case ListIdentityMilestonesRole::Any:
    return std::nullopt;
  case ListIdentityMilestonesRole::Participant:
    return "participant";
  case ListIdentityMilestonesRole::Responsible:
    return "responsible";
  case ListIdentityMilestonesRole::PromisedTo:
    return "promised_to";
  }
  throw InvalidArgument("unknown milestone person role");
}

std::optional<std::string> person_outcome(ListIdentityMilestonesOutcome outcome) {
  switch (outcome) {
  case ListIdentityMilestonesOutcome::Any:
    return std::nullopt;
  case ListIdentityMilestonesOutcome::Outstanding:
    return "outstanding";
  case ListIdentityMilestonesOutcome::Completed:
    return "completed";
  case ListIdentityMilestonesOutcome::Cancelled:
    return "cancelled";
  case ListIdentityMilestonesOutcome::Skipped:
    return "skipped";
  }
  throw InvalidArgument("unknown milestone outcome");
}

std::vector<Milestone> by_day(
    holder_context& context,
    const std::string& project_id,
    const std::string& first_day,
    const std::string& last_day,
    const std::optional<std::string>& role
) {
  checked_day(first_day, "first_day");
  checked_day(last_day, "last_day");
  require_project(context, project_id);
  require_read(context, project_id);
  return to_milestones(holder::card::MilestoneRepo(context.db)
                           .list_days_in_range(project_id, role, first_day, last_day));
}

std::vector<Milestone> by_instant(
    holder_context& context,
    const std::string& project_id,
    long long first_instant,
    long long last_instant,
    const std::optional<std::string>& role
) {
  require_project(context, project_id);
  require_read(context, project_id);
  return to_milestones(holder::card::MilestoneRepo(context.db)
                           .list_instants_in_range(project_id, role, first_instant, last_instant));
}

// The instants from the start of first_day to the end of last_day in zone, or the device's zone.
std::pair<long long, long long> instant_window(
    const std::string& first_day,
    const std::string& last_day,
    const std::optional<std::string>& time_zone
) {
  constexpr long long day = 24 * 60 * 60;
  const auto provider = holder::platform::time_zone_provider();
  const auto zone = time_zone ? *time_zone : provider->current_zone();
  try {
    const auto first = holder::platform::local_to_utc(
        *provider,
        zone,
        holder::model::milestone_day_utc_epoch(first_day)
    );
    const auto after = holder::platform::local_to_utc(
        *provider,
        zone,
        holder::model::milestone_day_utc_epoch(last_day) + day
    );
    return {first, after - 1};
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
}

Calendar calendar(
    holder_context& context,
    const std::string& project_id,
    const std::string& first_day,
    const std::string& last_day,
    const std::optional<std::string>& time_zone,
    bool include_cards
) {
  checked_day(first_day, "first_day");
  checked_day(last_day, "last_day");
  require_project(context, project_id);
  require_read(context, project_id);
  const auto [first_instant, last_instant] = instant_window(first_day, last_day, time_zone);
  Calendar out;
  holder::card::CardRepo cards(context.db);
  if (include_cards) {
    out.created_cards = cards.list_created_between(project_id, first_instant, last_instant);
    out.updated_cards = cards.list_updated_between(project_id, first_instant, last_instant);
  }

  holder::card::MilestoneRepo repo(context.db);
  auto milestones = repo.list_days_in_range(project_id, std::nullopt, first_day, last_day);
  for (auto& milestone :
       repo.list_instants_in_range(project_id, std::nullopt, first_instant, last_instant)) {
    if (std::ranges::none_of(milestones, [&](const auto& m) {
          return m.milestone_id == milestone.milestone_id;
        }))
      milestones.push_back(std::move(milestone));
  }
  std::ranges::sort(milestones, {}, [](const auto& m) {
    return std::tie(m.created_at, m.milestone_id);
  });
  // Titles for just the milestones' cards. A card that isn't live has no title here, and its
  // milestones are left out.
  std::map<std::string, std::optional<std::string>> titles;
  for (const auto& milestone : milestones) {
    auto [title, unseen] = titles.try_emplace(milestone.card_id);
    if (unseen) {
      if (auto card =
              cards.find_by_id(project_id, milestone.card_id, holder::model::CardScope::Live))
        title->second = std::move(card->title);
    }
    if (!title->second) continue;
    out.milestones.push_back({to_milestone(milestone), *title->second});
  }
  return out;
}

} // namespace

std::vector<Milestone> list_card_milestones(
    holder_context& context,
    std::string project_id,
    std::string card_id
) {
  return with_contract_errors([&] {
    return list(context, project_id, card_id);
  });
}

Milestone add_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const NewMilestone& milestone
) {
  return with_contract_errors([&] {
    return add(context, project_id, card_id, milestone);
  });
}

Milestone update_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string milestone_id,
    const MilestoneUpdate& request
) {
  return with_contract_errors([&] {
    return update(context, project_id, card_id, milestone_id, request);
  });
}

std::vector<Milestone> remove_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string milestone_id
) {
  return with_contract_errors([&] {
    return remove(context, project_id, card_id, milestone_id);
  });
}

Page<Milestone> list_identity_milestones(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    ListIdentityMilestonesRole role,
    std::optional<std::string> counterpart_id,
    ListIdentityMilestonesOutcome outcome,
    std::optional<std::string> kind,
    std::optional<std::string> date_role,
    std::optional<std::string> first_day,
    std::optional<std::string> last_day,
    std::optional<long long> first_instant,
    std::optional<long long> last_instant,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  if (counterpart_id && role == ListIdentityMilestonesRole::Any)
    throw InvalidArgument("counterpart_id requires a specific role");
  if ((first_day || last_day) && (first_instant || last_instant))
    throw InvalidArgument("use calendar days or instants, not both");
  if (first_day) checked_day(*first_day, "first_day");
  if (last_day) checked_day(*last_day, "last_day");
  holder::card::PersonMilestoneQuery query{
      person_role(role),
      counterpart_id,
      person_outcome(outcome),
      kind,
      date_role,
      first_day,
      last_day,
      first_instant,
      last_instant,
      std::nullopt
  };
  nlohmann::json scope = {
      {"project_id", project_id},
      {"identity_id", identity_id},
      {"role", role},
      {"counterpart_id", counterpart_id.value_or("")},
      {"outcome", outcome},
      {"kind", kind.value_or("")},
      {"date_role", date_role.value_or("")},
      {"first_day", first_day.value_or("")},
      {"last_day", last_day.value_or("")}
  };
  if (first_instant) scope["first_instant"] = *first_instant;
  if (last_instant) scope["last_instant"] = *last_instant;
  if (cursor) {
    const auto key = nlohmann::json::parse(cursor_detail::from_hex(*cursor), nullptr, false);
    if (!key.is_object() || key.value("query", nlohmann::json()) != scope ||
        !key.contains("sort_key") || !key.contains("milestone_id") ||
        !key["milestone_id"].is_string() ||
        key["milestone_id"].get_ref<const std::string&>().empty())
      throw InvalidArgument("invalid cursor for this milestone query");
    query.after = holder::card::MilestonePosition{
        cursor_detail::integer(key["sort_key"]),
        key["milestone_id"].get<std::string>()
    };
  }
  get_identity(context, project_id, identity_id);
  if (counterpart_id) get_identity(context, project_id, *counterpart_id);
  const auto result = holder::card::MilestoneRepo(context.db)
                          .list_for_person(project_id, identity_id, query, limit);
  Page<Milestone> page;
  page.items = to_milestones(result.items);
  if (result.next)
    page.next_cursor = encode_cursor(
        {{"query", scope},
         {"sort_key", result.next->sort_key},
         {"milestone_id", result.next->milestone_id}}
    );
  return page;
}

std::vector<Milestone> list_milestones_by_day(
    holder_context& context,
    std::string project_id,
    std::string first_day,
    std::string last_day,
    std::optional<std::string> role
) {
  return with_contract_errors([&] {
    return by_day(context, project_id, first_day, last_day, role);
  });
}

std::vector<Milestone> list_milestones_by_instant(
    holder_context& context,
    std::string project_id,
    long long first_instant,
    long long last_instant,
    std::optional<std::string> role
) {
  return with_contract_errors([&] {
    return by_instant(context, project_id, first_instant, last_instant, role);
  });
}

Calendar get_calendar(
    holder_context& context,
    std::string project_id,
    std::string first_day,
    std::string last_day,
    std::optional<std::string> time_zone,
    bool include_cards
) {
  return with_contract_errors([&] {
    return calendar(context, project_id, first_day, last_day, time_zone, include_cards);
  });
}

} // namespace holder::contract
