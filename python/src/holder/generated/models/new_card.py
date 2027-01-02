from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.new_card_card_type import NewCardCardType
from ..types import UNSET, Unset

T = TypeVar("T", bound="NewCard")


@_attrs_define
class NewCard:
    """A card to create.

    Attributes:
        title (str): The card's title.
        content (str | Unset): The card's body. Default: ''.
        parent_card_id (None | str | Unset): The card's parent; null or omitted for a root card.
        sort_key (float | Unset): The card's place among its siblings; omit to let Holder choose.
        created_at (int | Unset): When the card was created, for imports; omit for now.
        updated_at (int | Unset): When the card was last changed, for imports; omit to use created_at.
        written_by_ai (bool | Unset): Credit an assistant for this card's initial text. Default: False.
        card_type (NewCardCardType | Unset): script for a program, whose first block of Python is its code. Holder makes
            the other types itself. Default: NewCardCardType.PLAIN.
    """

    title: str
    content: str | Unset = ""
    parent_card_id: None | str | Unset = UNSET
    sort_key: float | Unset = UNSET
    created_at: int | Unset = UNSET
    updated_at: int | Unset = UNSET
    written_by_ai: bool | Unset = False
    card_type: NewCardCardType | Unset = NewCardCardType.PLAIN

    def to_dict(self) -> dict[str, Any]:
        title = self.title

        content = self.content

        parent_card_id: None | str | Unset
        if isinstance(self.parent_card_id, Unset):
            parent_card_id = UNSET
        else:
            parent_card_id = self.parent_card_id

        sort_key = self.sort_key

        created_at = self.created_at

        updated_at = self.updated_at

        written_by_ai = self.written_by_ai

        card_type: str | Unset = UNSET
        if not isinstance(self.card_type, Unset):
            card_type = self.card_type.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "title": title,
            }
        )
        if content is not UNSET:
            field_dict["content"] = content
        if parent_card_id is not UNSET:
            field_dict["parent_card_id"] = parent_card_id
        if sort_key is not UNSET:
            field_dict["sort_key"] = sort_key
        if created_at is not UNSET:
            field_dict["created_at"] = created_at
        if updated_at is not UNSET:
            field_dict["updated_at"] = updated_at
        if written_by_ai is not UNSET:
            field_dict["written_by_ai"] = written_by_ai
        if card_type is not UNSET:
            field_dict["card_type"] = card_type

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        title = d.pop("title")

        content = d.pop("content", UNSET)

        def _parse_parent_card_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        parent_card_id = _parse_parent_card_id(d.pop("parent_card_id", UNSET))

        sort_key = d.pop("sort_key", UNSET)

        created_at = d.pop("created_at", UNSET)

        updated_at = d.pop("updated_at", UNSET)

        written_by_ai = d.pop("written_by_ai", UNSET)

        _card_type = d.pop("card_type", UNSET)
        card_type: NewCardCardType | Unset
        if isinstance(_card_type, Unset):
            card_type = UNSET
        else:
            card_type = NewCardCardType(_card_type)

        new_card = cls(
            title=title,
            content=content,
            parent_card_id=parent_card_id,
            sort_key=sort_key,
            created_at=created_at,
            updated_at=updated_at,
            written_by_ai=written_by_ai,
            card_type=card_type,
        )

        return new_card
