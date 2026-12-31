from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.milestone_resolution_outcome import MilestoneResolutionOutcome

T = TypeVar("T", bound="MilestoneResolution")


@_attrs_define
class MilestoneResolution:
    """The current outcome recorded by the user. It neither requires nor supplies a date.

    Attributes:
        outcome (MilestoneResolutionOutcome): Outstanding until explicitly completed, cancelled or skipped. Only
            outstanding milestones remain open.
    """

    outcome: MilestoneResolutionOutcome

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        outcome = MilestoneResolutionOutcome(d.pop("outcome"))

        milestone_resolution = cls(
            outcome=outcome,
        )

        return milestone_resolution
