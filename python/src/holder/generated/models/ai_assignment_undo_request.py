from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_assignment_undo_request_action import AiAssignmentUndoRequestAction

T = TypeVar("T", bound="AiAssignmentUndoRequest")


@_attrs_define
class AiAssignmentUndoRequest:
    """Preview or confirm a selection from a local assignment. No card contents are accepted.

    Attributes:
        project_id (str): Project containing the assignment.
        action (AiAssignmentUndoRequestAction): Preview without writing, or confirm the preview.
        saves (list[str]): Full original Git commit IDs to consider, at most sixteen. Never expanded automatically.
        trash (list[str]): Creation saves explicitly chosen for Trash at confirmation. Empty during preview.
        preview (str): Empty during preview. Echo the returned preview for the same selection to confirm.
    """

    project_id: str
    action: AiAssignmentUndoRequestAction
    saves: list[str]
    trash: list[str]
    preview: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        action = self.action.value

        saves = self.saves

        trash = self.trash

        preview = self.preview

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "action": action,
                "saves": saves,
                "trash": trash,
                "preview": preview,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        action = AiAssignmentUndoRequestAction(d.pop("action"))

        saves = cast(list[str], d.pop("saves"))

        trash = cast(list[str], d.pop("trash"))

        preview = d.pop("preview")

        ai_assignment_undo_request = cls(
            project_id=project_id,
            action=action,
            saves=saves,
            trash=trash,
            preview=preview,
        )

        return ai_assignment_undo_request
