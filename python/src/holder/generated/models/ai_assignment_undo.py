from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_assignment_undo_change import AiAssignmentUndoChange


T = TypeVar("T", bound="AiAssignmentUndo")


@_attrs_define
class AiAssignmentUndo:
    """Result for the selected saves. Show the original changes and any later work in History.

    Attributes:
        preview (str): Identifies the reviewed state and selection. Empty after confirmation.
        head_oid (str): Project revision used for the preview, for comparing later changes.
        changes (list[AiAssignmentUndoChange]): One outcome per selected save in the assignment's order.
    """

    preview: str
    head_oid: str
    changes: list[AiAssignmentUndoChange]

    def to_dict(self) -> dict[str, Any]:
        preview = self.preview

        head_oid = self.head_oid

        changes = []
        for changes_item_data in self.changes:
            changes_item = changes_item_data.to_dict()
            changes.append(changes_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "preview": preview,
                "head_oid": head_oid,
                "changes": changes,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_assignment_undo_change import (
            AiAssignmentUndoChange,
        )

        d = dict(src_dict)
        preview = d.pop("preview")

        head_oid = d.pop("head_oid")

        changes = []
        _changes = d.pop("changes")
        for changes_item_data in _changes:
            changes_item = AiAssignmentUndoChange.from_dict(changes_item_data)

            changes.append(changes_item)

        ai_assignment_undo = cls(
            preview=preview,
            head_oid=head_oid,
            changes=changes,
        )

        return ai_assignment_undo
