#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include <holder/holder_api.h>

namespace {
using namespace holder::contract;

const Goal language_goal{{{std::nullopt, Known{KnownFactKind::DocumentSourceLanguage}}}};
const Action detect{
    "detect",
    {{std::nullopt, Known{KnownFactKind::DocumentLanguageSample}}},
    {{std::nullopt, Observe{ObserveFactKind::DocumentSourceLanguage}}},
    1
};
} // namespace

TEST_CASE(
    "A new sampling Action participates in planning without altering the detector",
    "[planning]"
) {
  PlanningRequest request{{}, language_goal, {detect}, 20};
  CHECK(plan_actions(request).status == PlanStatus::Unreachable);
  request.actions.push_back(
      {"sample-interior", {}, {{Fact{LanguageSample{.value = "page-2"}}, std::nullopt}}, 3}
  );
  auto result = plan_actions(request);
  REQUIRE(result.status == PlanStatus::Found);
  CHECK(result.action_ids == std::vector<std::string>{"sample-interior", "detect"});

  request.actions.push_back(
      {"sample-saved", {}, {{Fact{LanguageSample{.value = "saved"}}, std::nullopt}}, 1}
  );
  CHECK(plan_actions(request).action_ids == std::vector<std::string>{"sample-saved", "detect"});
  request.max_expansions = 1;
  CHECK(plan_actions(request).status == PlanStatus::BudgetExhausted);
}

TEST_CASE("A projected observation can satisfy presence but never value equality", "[planning]") {
  PlanningRequest request{{{LanguageSample{.value = "saved"}}}, language_goal, {detect}, 10};
  REQUIRE(plan_actions(request).action_ids == std::vector<std::string>{"detect"});
  request.goal = {{{Fact{SourceLanguage{.value = "fr"}}, std::nullopt}}};
  CHECK(plan_actions(request).status == PlanStatus::Unreachable);
  request.state.facts.push_back(SourceLanguage{.value = "fr"});
  const auto result = plan_actions(request);
  CHECK(result.status == PlanStatus::Found);
  CHECK(result.action_ids.empty());

  request.state.facts.push_back(SourceLanguage{.value = "en"});
  CHECK_THROWS_AS(plan_actions(request), InvalidArgument);
}

TEST_CASE("The context-free C Planner validates and decodes domain fact variants", "[planning]") {
  const holder_source_language french{HOLDER_SOURCE_LANGUAGE_KIND_DEFAULT, "fr"};
  holder_fact fact{};
  fact.tag = HOLDER_FACT_SOURCE_LANGUAGE;
  fact.value.source_language = &french;
  const holder_condition condition{&fact, nullptr};
  holder_planning_request request{{{&fact, 1}}, {{&condition, 1}}, {}, 5};
  auto* arena = holder_arena_new();
  REQUIRE(arena != nullptr);
  const holder_plan* result = nullptr;
  holder_error* error = nullptr;
  CHECK(holder_plan_actions(&request, arena, &result, &error) == HOLDER_OK);
  REQUIRE(result != nullptr);
  CHECK(result->status == HOLDER_PLAN_STATUS_FOUND);
  CHECK(result->action_ids.count == 0);
  fact.value.source_language = nullptr;
  CHECK(holder_plan_actions(&request, arena, &result, &error) == HOLDER_ERROR_INVALID_ARGUMENT);
  holder_error_destroy(error);
  holder_arena_free(arena);
}
