from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.history_attribution import HistoryAttribution


T = TypeVar("T", bound="CardHistorySave")


@_attrs_define
class CardHistorySave:
    """One exact commit saved for a card.

    Attributes:
        oid (str): The full commit ID.
        parent_oids (list[str]): The commit's parents.
        authored_at (int): When the commit was authored.
        committed_at (int): When the commit was committed.
        message (str): The commit message. Where Git's history has only the ID of a card, file or storage location, this
            has its name.
        attribution (HistoryAttribution | Unset): The project's current interpretation of a Git author. It confers no
            access or proof of authorship.
    """

    oid: str
    parent_oids: list[str]
    authored_at: int
    committed_at: int
    message: str
    attribution: HistoryAttribution | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        oid = self.oid

        parent_oids = self.parent_oids

        authored_at = self.authored_at

        committed_at = self.committed_at

        message = self.message

        attribution: dict[str, Any] | Unset = UNSET
        if not isinstance(self.attribution, Unset):
            attribution = self.attribution.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "oid": oid,
                "parent_oids": parent_oids,
                "authored_at": authored_at,
                "committed_at": committed_at,
                "message": message,
            }
        )
        if attribution is not UNSET:
            field_dict["attribution"] = attribution

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.history_attribution import HistoryAttribution

        d = dict(src_dict)
        oid = d.pop("oid")

        parent_oids = cast(list[str], d.pop("parent_oids"))

        authored_at = d.pop("authored_at")

        committed_at = d.pop("committed_at")

        message = d.pop("message")

        _attribution = d.pop("attribution", UNSET)
        attribution: HistoryAttribution | Unset
        if isinstance(_attribution, Unset):
            attribution = UNSET
        else:
            attribution = HistoryAttribution.from_dict(_attribution)

        card_history_save = cls(
            oid=oid,
            parent_oids=parent_oids,
            authored_at=authored_at,
            committed_at=committed_at,
            message=message,
            attribution=attribution,
        )

        return card_history_save
