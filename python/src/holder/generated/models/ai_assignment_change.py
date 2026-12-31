from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="AiAssignmentChange")


@_attrs_define
class AiAssignmentChange:
    """One selected change in order, with exact Git saves when confirmed on this device.

    Attributes:
        kind (str): create, edit, tag or link.
        card_id (str): The affected card ID, empty if unknown.
        target_id (str): The destination of a link or the parent of a delegated summary, empty otherwise.
        status (str): The apply outcome, including locked, not_attempted or uncertain for unfinished work.
        commit_oid (str): Full Git commit ID. Empty means no confirmed save is available.
        undo_status (str): The undo outcome, empty if undo has not started.
        undo_oid (str): Full Git commit ID of a confirmed reversal, empty otherwise.
        source_id (None | str | Unset): Source note of a delegated summary, even if no card was created.
    """

    kind: str
    card_id: str
    target_id: str
    status: str
    commit_oid: str
    undo_status: str
    undo_oid: str
    source_id: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        card_id = self.card_id

        target_id = self.target_id

        status = self.status

        commit_oid = self.commit_oid

        undo_status = self.undo_status

        undo_oid = self.undo_oid

        source_id: None | str | Unset
        if isinstance(self.source_id, Unset):
            source_id = UNSET
        else:
            source_id = self.source_id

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
        if source_id is not UNSET:
            field_dict["source_id"] = source_id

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

        def _parse_source_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        source_id = _parse_source_id(d.pop("source_id", UNSET))

        ai_assignment_change = cls(
            kind=kind,
            card_id=card_id,
            target_id=target_id,
            status=status,
            commit_oid=commit_oid,
            undo_status=undo_status,
            undo_oid=undo_oid,
            source_id=source_id,
        )

        return ai_assignment_change
