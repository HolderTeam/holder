"""Core's context-free Planner."""

from authoring import Contract

from .models import Plan, PlanningRequest


def register(contract: Contract) -> None:
    @contract.runtime_operation(context="none")
    def plan_actions(request: PlanningRequest) -> Plan:
        """Find a lowest-cost sequence of Actions that projects the Goal.

        Equal-cost choices follow discovery order using the supplied Action order.
        Exactly one form is required per condition and effect. An observation
        can support a presence condition during search, but cannot establish
        equality to a concrete value. Projected facts are never observations.
        The operation does not execute Actions or mutate the input State.
        """
