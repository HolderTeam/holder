from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="AiAssignmentUndoChange")


@_attrs_define
class AiAssignmentUndoChange:
    """One requested save in the original plan order.

    Attributes:
        commit_oid (str): Original Git commit ID.
        status (str): ready, trash, undone, not_selected, dependent, kept, changed, missing, unavailable,
            history_limit, outside_history, uncertain, locked, not_attempted or stale.
            history_limit means the bounded search stopped early. outside_history means the
            recorded save is readable but absent from the card's current history.
            Only ready and explicitly confirmed trash steps can write.
        title (str): Current card title for local review, empty if unavailable.
        value (str): Tag or link target ID for local review, empty otherwise.
        target_title (str | Unset): Current title of the linked card in this project, if available. Only for display.
    """

    commit_oid: str
    status: str
    title: str
    value: str
    target_title: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        commit_oid = self.commit_oid

        status = self.status

        title = self.title

        value = self.value

        target_title = self.target_title

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "commit_oid": commit_oid,
                "status": status,
                "title": title,
                "value": value,
            }
        )
        if target_title is not UNSET:
            field_dict["target_title"] = target_title

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        commit_oid = d.pop("commit_oid")

        status = d.pop("status")

        title = d.pop("title")

        value = d.pop("value")

        target_title = d.pop("target_title", UNSET)

        ai_assignment_undo_change = cls(
            commit_oid=commit_oid,
            status=status,
            title=title,
            value=value,
            target_title=target_title,
        )

        return ai_assignment_undo_change
