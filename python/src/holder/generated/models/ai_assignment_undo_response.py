from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_assignment_undo import AiAssignmentUndo


T = TypeVar("T", bound="AiAssignmentUndoResponse")


@_attrs_define
class AiAssignmentUndoResponse:
    """Local preview or recorded undo outcomes.

    Attributes:
        ok (bool): Whether the request was processed. Check each individual outcome.
        data (AiAssignmentUndo): Result for the selected saves. Show the original changes and any later work in History.
    """

    ok: bool
    data: AiAssignmentUndo

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = self.data.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "ok": ok,
                "data": data,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_assignment_undo import AiAssignmentUndo

        d = dict(src_dict)
        ok = d.pop("ok")

        data = AiAssignmentUndo.from_dict(d.pop("data"))

        ai_assignment_undo_response = cls(
            ok=ok,
            data=data,
        )

        return ai_assignment_undo_response
