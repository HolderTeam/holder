from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="PlanningStep")


@_attrs_define
class PlanningStep:
    """One Action that actually ran.

    Attributes:
        action_id (str): The executed Action and its bound inputs.
        cost (int): The cost supplied to the Planner for this Action.
        outcome (str): Whether the Action established an observation, was inconclusive, blocked further execution, or
            was cancelled.
        detail (str): Domain evidence for the outcome without sampled document text.
    """

    action_id: str
    cost: int
    outcome: str
    detail: str

    def to_dict(self) -> dict[str, Any]:
        action_id = self.action_id

        cost = self.cost

        outcome = self.outcome

        detail = self.detail

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "action_id": action_id,
                "cost": cost,
                "outcome": outcome,
                "detail": detail,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        action_id = d.pop("action_id")

        cost = d.pop("cost")

        outcome = d.pop("outcome")

        detail = d.pop("detail")

        planning_step = cls(
            action_id=action_id,
            cost=cost,
            outcome=outcome,
            detail=detail,
        )

        return planning_step
