from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.extraction_decision_mode import ExtractionDecisionMode

T = TypeVar("T", bound="ExtractionDecision")


@_attrs_define
class ExtractionDecision:
    """How to save an extraction preview.

    Attributes:
        mode (ExtractionDecisionMode): Create a missing extraction, revise the selected extraction, or keep a separate
            document.
    """

    mode: ExtractionDecisionMode

    def to_dict(self) -> dict[str, Any]:
        mode = self.mode.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "mode": mode,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        mode = ExtractionDecisionMode(d.pop("mode"))

        extraction_decision = cls(
            mode=mode,
        )

        return extraction_decision
