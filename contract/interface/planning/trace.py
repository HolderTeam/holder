"""Execution evidence returned by domain operations that use the Planner."""

from authoring import Int32, Record


class PlanningStep(Record):
    """One Action that actually ran."""

    action_id: str
    """The executed Action and its bound inputs."""
    cost: Int32
    """The cost supplied to the Planner for this Action."""
    outcome: str
    """Whether the Action established an observation, was inconclusive, blocked further execution, or was cancelled."""
    detail: str
    """Domain evidence for the outcome without sampled document text."""


class PlanningTrace(Record):
    """Observed execution of a Goal against one input."""

    status: str
    """Execution status. May report success, exhausted alternatives or budget, blocking evidence, cancellation,
    or that the Goal was unavailable or unnecessary."""
    steps: list[PlanningStep]
    """Actions that ran in execution order."""
