from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="MovedCard")


@_attrs_define
class MovedCard:
    """The ID a card had, and the one it has in its new project.

    Attributes:
        old_card_id (str):
        new_card_id (str):
    """

    old_card_id: str
    new_card_id: str

    def to_dict(self) -> dict[str, Any]:
        old_card_id = self.old_card_id

        new_card_id = self.new_card_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "old_card_id": old_card_id,
                "new_card_id": new_card_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        old_card_id = d.pop("old_card_id")

        new_card_id = d.pop("new_card_id")

        moved_card = cls(
            old_card_id=old_card_id,
            new_card_id=new_card_id,
        )

        return moved_card
