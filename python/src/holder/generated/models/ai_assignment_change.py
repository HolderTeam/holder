from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiAssignmentChange")


@_attrs_define
class AiAssignmentChange:
    """One selected change in order, with exact Git saves when confirmed on this device.

    Attributes:
        kind (str): create, edit, tag or link.
        card_id (str): The affected card ID, empty if unknown.
        target_id (str): The other card ID for a resolved link, empty otherwise.
        status (str): The apply outcome, including locked, not_attempted or uncertain for unfinished work.
        commit_oid (str): Full Git commit ID. Empty means no confirmed save is available.
        undo_status (str): The undo outcome, empty if undo has not started.
        undo_oid (str): Full Git commit ID of a confirmed reversal, empty otherwise.
    """

    kind: str
    card_id: str
    target_id: str
    status: str
    commit_oid: str
    undo_status: str
    undo_oid: str

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        card_id = self.card_id

        target_id = self.target_id

        status = self.status

        commit_oid = self.commit_oid

        undo_status = self.undo_status

        undo_oid = self.undo_oid

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "card_id": card_id,
                "target_id": target_id,
                "status": status,
                "commit_oid": commit_oid,
                "undo_status": undo_status,
                "undo_oid": undo_oid,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = d.pop("kind")

        card_id = d.pop("card_id")

        target_id = d.pop("target_id")

        status = d.pop("status")

        commit_oid = d.pop("commit_oid")

        undo_status = d.pop("undo_status")

        undo_oid = d.pop("undo_oid")

        ai_assignment_change = cls(
            kind=kind,
            card_id=card_id,
            target_id=target_id,
            status=status,
            commit_oid=commit_oid,
            undo_status=undo_status,
            undo_oid=undo_oid,
        )

        return ai_assignment_change
