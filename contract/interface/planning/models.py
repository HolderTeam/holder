"""The values exchanged with Holder's Planner."""

from typing import Annotated, Literal

from authoring import Field, Int32, PlanningFact, PlanningFacts, Record

type Fact = Annotated[PlanningFact, PlanningFacts(__package__)]
"""One domain-owned fact and its observed value."""

type FactKind = Annotated[str, PlanningFacts(__package__)]
"""The identity of a declared fact."""


class Known(Record):
    """A condition requiring a value of the specified fact kind."""

    fact_kind: FactKind
    """The fact that must have a value."""


class Observe(Record):
    """An effect whose value can only be supplied by execution."""

    fact_kind: FactKind
    """The fact that successful execution may establish."""


class Condition(Record):
    """Require an exact fact or any value of a fact kind."""

    exact: Fact | None = None
    """The required value, when matching by equality."""
    known: Known | None = None
    """The required fact kind, when matching by presence."""


class Effect(Record):
    """Project one assignment or one observation."""

    assign: Fact | None = None
    """The exact value projected by this Action."""
    observe: Observe | None = None
    """The fact whose value this Action may learn."""


class State(Record):
    """Observed facts for one input and run."""

    facts: list[Fact]
    """At most one observed value per fact kind. Absence means unknown."""


class Goal(Record):
    """Conditions to satisfy together."""

    conditions: list[Condition]
    """Every condition must hold."""


class Action(Record):
    """An available step offered by the host."""

    action_id: Annotated[str, Field(min_length=1)]
    """Identifies the Action with its inputs bound for this request."""
    preconditions: list[Condition]
    """Conditions that must hold before the step."""
    effects: list[Effect]
    """Projected assignments and observations if the step succeeds."""
    cost: Annotated[Int32, Field(ge=1)]
    """Relative cost of the step."""


class PlanningRequest(Record):
    """Inputs to a bounded, context-free planning call."""

    state: State
    """The observed State."""
    goal: Goal
    """The Goal to satisfy."""
    actions: list[Action]
    """Available Actions in stable order, with unique IDs."""
    max_expansions: Annotated[Int32, Field(ge=1)]
    """Maximum number of projected States expanded."""


class Plan(Record):
    """The result of searching from the supplied State."""

    status: Literal["found", "unreachable", "budget_exhausted"]
    """Outcome of the bounded search."""
    action_ids: list[str]
    """Ordered steps. Empty when the Goal already holds or no plan was found."""
