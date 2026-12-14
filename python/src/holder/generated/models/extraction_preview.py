from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.extraction import Extraction
    from ..models.planning_trace import PlanningTrace


T = TypeVar("T", bound="ExtractionPreview")


@_attrs_define
class ExtractionPreview:
    """A temporary result of an explicit PDF rerun.

    Attributes:
        preview_id (str): The daemon's temporary ID for this preview.
        result (Extraction): A durable project resource containing extracted text and its source.
        base_revision (None | str): The Git commit containing the saved extraction reviewed for replacement, if
            selected.
        planning_trace (None | PlanningTrace | Unset): The Actions that ran when automatic OCR language selection was
            requested.
    """

    preview_id: str
    result: Extraction
    base_revision: None | str
    planning_trace: None | PlanningTrace | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.planning_trace import PlanningTrace

        preview_id = self.preview_id

        result = self.result.to_dict()

        base_revision: None | str
        base_revision = self.base_revision

        planning_trace: dict[str, Any] | None | Unset
        if isinstance(self.planning_trace, Unset):
            planning_trace = UNSET
        elif isinstance(self.planning_trace, PlanningTrace):
            planning_trace = self.planning_trace.to_dict()
        else:
            planning_trace = self.planning_trace

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "preview_id": preview_id,
                "result": result,
                "base_revision": base_revision,
            }
        )
        if planning_trace is not UNSET:
            field_dict["planning_trace"] = planning_trace

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.extraction import Extraction
        from ..models.planning_trace import PlanningTrace

        d = dict(src_dict)
        preview_id = d.pop("preview_id")

        result = Extraction.from_dict(d.pop("result"))

        def _parse_base_revision(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        base_revision = _parse_base_revision(d.pop("base_revision"))

        def _parse_planning_trace(data: object) -> None | PlanningTrace | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                planning_trace_type_0 = PlanningTrace.from_dict(data)

                return planning_trace_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(None | PlanningTrace | Unset, data)

        planning_trace = _parse_planning_trace(d.pop("planning_trace", UNSET))

        extraction_preview = cls(
            preview_id=preview_id,
            result=result,
            base_revision=base_revision,
            planning_trace=planning_trace,
        )

        return extraction_preview
