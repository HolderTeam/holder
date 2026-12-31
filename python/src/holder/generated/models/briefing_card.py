from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="BriefingCard")


@_attrs_define
class BriefingCard:
    """One live card link, including the recorded reason for showing the card.

    Attributes:
        card_id (str):
        title (str): The card title.
        role (str): The link kind as recorded, such as mentions or authored_by.
        updated_at (int): When the card changed. This says nothing about when the people met.
    """

    card_id: str
    title: str
    role: str
    updated_at: int

    def to_dict(self) -> dict[str, Any]:
        card_id = self.card_id

        title = self.title

        role = self.role

        updated_at = self.updated_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_id": card_id,
                "title": title,
                "role": role,
                "updated_at": updated_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        card_id = d.pop("card_id")

        title = d.pop("title")

        role = d.pop("role")

        updated_at = d.pop("updated_at")

        briefing_card = cls(
            card_id=card_id,
            title=title,
            role=role,
            updated_at=updated_at,
        )

        return briefing_card
