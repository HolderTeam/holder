from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiCardOutcome")


@_attrs_define
class AiCardOutcome:
    """One result in the order of the approved selection.

    Attributes:
        card_id (str): The affected card ID, empty if the step was not attempted or creation could not be confirmed.
        status (str): created, updated, stale (review the latest version), undone, changed, missing, uncertain, locked
            or not_created. Connections and plans may also report added, existing, duplicate, invalid, target_changed or
            not_attempted. Undo may report kept when later work depends on a created card, or undo_pending for changes it
            could not reach.
    """

    card_id: str
    status: str

    def to_dict(self) -> dict[str, Any]:
        card_id = self.card_id

        status = self.status

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_id": card_id,
                "status": status,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        card_id = d.pop("card_id")

        status = d.pop("status")

        ai_card_outcome = cls(
            card_id=card_id,
            status=status,
        )

        return ai_card_outcome
