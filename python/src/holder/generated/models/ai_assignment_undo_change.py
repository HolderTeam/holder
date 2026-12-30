from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiAssignmentUndoChange")


@_attrs_define
class AiAssignmentUndoChange:
    """One requested save in the original plan order.

    Attributes:
        commit_oid (str): Original Git commit ID.
        status (str): ready, trash, undone, not_selected, dependent, kept, changed, missing, unavailable,
            uncertain, locked or stale. Only ready and explicitly confirmed trash steps can write.
        title (str): Current card title for local review, empty if unavailable.
        value (str): Tag or link target for local review, empty otherwise.
    """

    commit_oid: str
    status: str
    title: str
    value: str

    def to_dict(self) -> dict[str, Any]:
        commit_oid = self.commit_oid

        status = self.status

        title = self.title

        value = self.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "commit_oid": commit_oid,
                "status": status,
                "title": title,
                "value": value,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        commit_oid = d.pop("commit_oid")

        status = d.pop("status")

        title = d.pop("title")

        value = d.pop("value")

        ai_assignment_undo_change = cls(
            commit_oid=commit_oid,
            status=status,
            title=title,
            value=value,
        )

        return ai_assignment_undo_change
