#include "api/Contract.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <type_traits>

namespace holder::contract {
namespace {

// Only the search can hold a projected observation (monostate). The contract's
// State holds concrete facts exclusively.
using Value = std::variant<std::monostate, std::string, bool, std::int32_t, long long, double>;
using Facts = std::map<std::size_t, Value>;

struct Requirement {
  std::size_t kind;
  Value value;
};

struct Step {
  std::vector<Requirement> preconditions;
  Facts effects;
};

Requirement exact(const Fact& fact) {
  return {
      fact.index(),
      std::visit(
          [](const auto& typed) -> Value {
            if constexpr (std::is_enum_v<std::decay_t<decltype(typed.value)>>)
              return static_cast<long long>(typed.value);
            else
              return typed.value;
          },
          fact
      )
  };
}

template <typename Kind> std::size_t kind_index(Kind kind) {
  // Fact and both FactKind choices are expanded in the same registry order.
  const auto index = static_cast<std::size_t>(kind);
  if (index >= std::variant_size_v<Fact>) throw InvalidArgument("Unknown planning fact kind.");
  return index;
}

std::vector<Requirement> requirements(const std::vector<Condition>& conditions) {
  std::vector<Requirement> result;
  result.reserve(conditions.size());
  for (const auto& condition : conditions) {
    if (condition.exact.has_value() == condition.known.has_value())
      throw InvalidArgument("A condition requires exactly one of exact and known.");
    result.push_back(
        condition.exact ? exact(*condition.exact)
                        : Requirement{kind_index(condition.known->fact_kind), {}}
    );
  }
  return result;
}

void insert(Facts& facts, Requirement entry) {
  if (!facts.emplace(entry.kind, std::move(entry.value)).second)
    throw InvalidArgument("A fact kind may occur only once in State or an Action's effects.");
}

bool satisfies(const Facts& facts, const std::vector<Requirement>& required) {
  return std::ranges::all_of(required, [&](const Requirement& condition) {
    auto found = facts.find(condition.kind);
    return found != facts.end() && (std::holds_alternative<std::monostate>(condition.value) ||
                                    found->second == condition.value);
  });
}

struct Node {
  const Facts* facts;
  std::size_t parent;
  std::size_t action;
};

} // namespace

Plan plan_actions(const PlanningRequest& request) {
  if (request.max_expansions < 1) throw InvalidArgument("The planning budget must be positive.");
  Facts initial;
  for (const auto& fact : request.state.facts)
    insert(initial, exact(fact));
  const auto goal = requirements(request.goal.conditions);
  std::vector<Step> steps;
  std::set<std::string_view> ids;
  steps.reserve(request.actions.size());
  for (const auto& action : request.actions) {
    if (action.action_id.empty() || !ids.insert(action.action_id).second || action.cost < 1)
      throw InvalidArgument("Planning Actions require unique nonempty IDs and positive costs.");
    Step step{requirements(action.preconditions), {}};
    for (const auto& effect : action.effects) {
      if (effect.assign.has_value() == effect.observe.has_value())
        throw InvalidArgument("An effect requires exactly one of assign and observe.");
      insert(
          step.effects,
          effect.assign ? exact(*effect.assign)
                        : Requirement{kind_index(effect.observe->fact_kind), {}}
      );
    }
    steps.push_back(std::move(step));
  }

  using QueueEntry = std::pair<std::int64_t, std::size_t>;
  std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<>> open;
  std::map<Facts, std::int64_t> best;
  auto start = best.emplace(std::move(initial), 0).first;
  std::vector<Node> nodes{{&start->first, 0, 0}};
  open.emplace(0, 0);
  auto remaining = request.max_expansions;
  while (!open.empty()) {
    const auto [cost, index] = open.top();
    open.pop();
    const auto node = nodes[index];
    if (best.at(*node.facts) != cost) continue;
    if (satisfies(*node.facts, goal)) {
      Plan result{PlanStatus::Found, {}};
      for (auto current = index; current != 0; current = nodes[current].parent)
        result.action_ids.push_back(request.actions[nodes[current].action].action_id);
      std::ranges::reverse(result.action_ids);
      return result;
    }
    if (remaining-- == 0) return {PlanStatus::BudgetExhausted, {}};
    for (std::size_t action = 0; action < steps.size(); ++action) {
      const auto& step = steps[action];
      if (!satisfies(*node.facts, step.preconditions)) continue;
      Facts next = *node.facts;
      for (const auto& [kind, value] : step.effects)
        next.insert_or_assign(kind, value);
      const auto next_cost = cost + request.actions[action].cost;
      auto [entry, added] = best.try_emplace(std::move(next), next_cost);
      if (!added && entry->second <= next_cost) continue;
      entry->second = next_cost;
      open.emplace(next_cost, nodes.size());
      nodes.push_back({&entry->first, index, action});
    }
  }
  return {PlanStatus::Unreachable, {}};
}
} // namespace holder::contract
