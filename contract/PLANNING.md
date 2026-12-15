# Goal-Oriented Action Planning

Holder uses GOAP for operations that can reach an outcome through a choice of
Actions. A caller supplies a **Goal**, the observed **State**, and the
**Actions** available on this device. The context-free Core **Planner** finds
a minimum-cost sequence within the supplied search budget. Costs are positive
and ties follow discovery order. A search can succeed with an empty plan,
exhaust its alternatives, or reach its budget.

## Declare a fact

In the owning domain's model module, subclass `PlanningFact`. Declare a
unique string-literal `kind` with the same default and a documented, typed
`value`. Use a namespaced kind such as
`document.source_language`. Add new model modules to `DECLARATION_ORDER`
before the planning models. `PlanningFacts` assembles the union of fact
records and the kind choices from those declarations. Run the usual
contract generation and verification. A new fact does not need changes
to the search or another domain's declaration.

State contains at most one accepted value per fact kind for the input in
focus. An absent fact is unknown. Goals and Action preconditions are
conjunctions. An exact condition compares a typed value. A `Known`
condition asks whether the kind has a value. An effect either assigns a
specific fact or uses `Observe` to project that execution may reveal one.

A projected observation can satisfy a presence condition in search. It
cannot satisfy equality to a concrete value. Run the first planned step,
record its actual outputs and outcome, and ask the Planner again with those
observations. Keep explanations and inconclusive findings in the execution
trace. Keep source text out of the trace.

## Register and run an Action

The host supplies each runnable Action's ID, preconditions, effects, cost,
and implementation. Bind the ID to concrete inputs for that attempt.
Actions exchange declared facts and can be reused across Goals. Their
implementations own evidence, platform permissions, cancellation and
engine access. Adding an alternative Action means supplying another
candidate to the same Planner.

The daemon's [execution loop](../daemon/src/planning/Execution.h) retires
each candidate after it runs, then plans again. PDF extraction and
translation both register [Detect Language](../daemon/src/translation/LanguageAction.cpp).
Background PDF extraction uses the planner when no OCR language override
is configured and falls back to the default recognizer if the plan cannot
select an installed language. The reviewed Automatic option asks the user
to choose a language in that case.
Android can call the generated context-free Planner through JNI with its
own process-local capabilities. Its current Latin OCR recognizer does not
select a language pack.

C represents a discriminated record with a tag and a pointer to its
typed payload. Kotlin receives a sealed interface with typed record
variants. Use the matching Core SDK and generated bindings. The Planner's
C operation is `holder_plan_actions`.
