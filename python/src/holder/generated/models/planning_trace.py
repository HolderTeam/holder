from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.planning_step import PlanningStep


T = TypeVar("T", bound="PlanningTrace")


@_attrs_define
class PlanningTrace:
    """Observed execution of a Goal against one input.

    Attributes:
        status (str): Execution status. May report success, exhausted alternatives or budget, blocking evidence,
            cancellation,
            or that the Goal was unavailable or unnecessary.
        steps (list[PlanningStep]): Actions that ran in execution order.
    """

    status: str
    steps: list[PlanningStep]

    def to_dict(self) -> dict[str, Any]:
        status = self.status

        steps = []
        for steps_item_data in self.steps:
            steps_item = steps_item_data.to_dict()
            steps.append(steps_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "status": status,
                "steps": steps,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.planning_step import PlanningStep

        d = dict(src_dict)
        status = d.pop("status")

        steps = []
        _steps = d.pop("steps")
        for steps_item_data in _steps:
            steps_item = PlanningStep.from_dict(steps_item_data)

            steps.append(steps_item)

        planning_trace = cls(
            status=status,
            steps=steps,
        )

        return planning_trace
