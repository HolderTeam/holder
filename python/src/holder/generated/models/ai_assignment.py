from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_assignment_change import AiAssignmentChange


T = TypeVar("T", bound="AiAssignment")


@_attrs_define
class AiAssignment:
    """A locally approved plan, retained independently of the conversation and its retries.

    Attributes:
        assignment_id (str): Stable local assignment ID.
        assistant (str): Assistant recorded by the daemon.
        approved_by (str): Local profile that approved the work.
        approved_at (int): Approval time in epoch seconds.
        changes (list[AiAssignmentChange]): The selected operations. An empty list means the local receipt is
            unavailable.
        delegation_status (str): Empty for reviewed changes. Otherwise the current or final state of delegated work.
    """

    assignment_id: str
    assistant: str
    approved_by: str
    approved_at: int
    changes: list[AiAssignmentChange]
    delegation_status: str

    def to_dict(self) -> dict[str, Any]:
        assignment_id = self.assignment_id

        assistant = self.assistant

        approved_by = self.approved_by

        approved_at = self.approved_at

        changes = []
        for changes_item_data in self.changes:
            changes_item = changes_item_data.to_dict()
            changes.append(changes_item)

        delegation_status = self.delegation_status

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "assignment_id": assignment_id,
                "assistant": assistant,
                "approved_by": approved_by,
                "approved_at": approved_at,
                "changes": changes,
                "delegation_status": delegation_status,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_assignment_change import AiAssignmentChange

        d = dict(src_dict)
        assignment_id = d.pop("assignment_id")

        assistant = d.pop("assistant")

        approved_by = d.pop("approved_by")

        approved_at = d.pop("approved_at")

        changes = []
        _changes = d.pop("changes")
        for changes_item_data in _changes:
            changes_item = AiAssignmentChange.from_dict(changes_item_data)

            changes.append(changes_item)

        delegation_status = d.pop("delegation_status")

        ai_assignment = cls(
            assignment_id=assignment_id,
            assistant=assistant,
            approved_by=approved_by,
            approved_at=approved_at,
            changes=changes,
            delegation_status=delegation_status,
        )

        return ai_assignment
