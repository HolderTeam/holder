#pragma once

#include "api/Contract.h"
#include "api/generated/DaemonTypes.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <optional>
#include <variant>

namespace holder::planning {

template <class Output> struct ObservationWithOutput {
  std::vector<contract::Fact> facts;
  std::string detail;
  bool blocked = false; // The outcome rules out proceeding with this Goal.
  // The caller can use action output that the Planner does not need for search.
  std::optional<Output> output = std::nullopt;
};

template <class Output> struct ActionWithOutput {
  contract::Action action;
  std::function<ObservationWithOutput<Output>(const contract::State&)> execute;
};

template <class Output> struct ExecutionWithOutput {
  contract::State state;
  api::PlanningTrace trace;
  std::optional<Output> output = std::nullopt;
};

using Observation = ObservationWithOutput<std::monostate>;
using AvailableAction = ActionWithOutput<std::monostate>;

// Each candidate is bound to one attempt. Repeating work requires a fresh candidate
// with new inputs. Start each search from observations, never from the projected State.
template <class Output = std::monostate>
ExecutionWithOutput<Output> execute(
    contract::State state,
    const contract::Goal& goal,
    std::vector<ActionWithOutput<Output>> available,
    const std::atomic<bool>& stop
) {
  using contract::PlanStatus;
  ExecutionWithOutput<Output> result{std::move(state), {"unreachable", {}}};
  while (!stop.load()) {
    contract::PlanningRequest request{result.state, goal, {}, 128};
    for (const auto& candidate : available)
      request.actions.push_back(candidate.action);
    const auto plan = contract::plan_actions(request);
    if (plan.status != PlanStatus::Found) {
      if (plan.status == PlanStatus::BudgetExhausted) result.trace.status = "budget_exhausted";
      return result;
    }
    if (plan.action_ids.empty()) {
      result.trace.status = "satisfied";
      return result;
    }
    auto selected = std::ranges::find_if(available, [&](const auto& candidate) {
      return candidate.action.action_id == plan.action_ids.front();
    });
    if (stop.load()) break;
    auto observed = selected->execute(result.state);
    result.trace.steps.push_back(
        {selected->action.action_id,
         selected->action.cost,
         stop.load()              ? "cancelled"
         : observed.blocked       ? "blocked"
         : observed.facts.empty() ? "inconclusive"
                                  : "observed",
         observed.detail}
    );
    if (stop.load()) break;
    if (observed.blocked) {
      result.trace.status = "blocked";
      return result;
    }
    if (observed.output.has_value()) result.output = std::move(observed.output);
    for (const auto& fact : observed.facts) {
      const auto previous =
          std::ranges::find_if(result.state.facts, [&](const contract::Fact& existing) {
            return existing.index() == fact.index();
          });
      if (previous == result.state.facts.end())
        result.state.facts.push_back(fact);
      else
        *previous = fact;
    }
    available.erase(selected);
  }
  result.trace.status = "cancelled";
  return result;
}

template <class Fact> const Fact* find(const contract::State& state) {
  for (const auto& fact : state.facts)
    if (const auto* typed = std::get_if<Fact>(&fact)) return typed;
  return nullptr;
}

} // namespace holder::planning
