from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card import Card
    from ..models.moved_card import MovedCard


T = TypeVar("T", bound="CardsMoved")


@_attrs_define
class CardsMoved:
    """A card in its new project, with what came along and what didn't.

    Attributes:
        card (Card): A card, with its content and tags.
        moved (list[MovedCard]): The card and every card below it, parents before their children.
        people_left_behind (list[str]): The IDs of people the cards were linked to, or who are credited on their
            attached files. They are only known in
            the project the cards came from, so those links stayed there.
        text_links_left_behind (int): How many [[links]] in cards' text no longer find their card, because it is now in
            another project than the text,
            or because the other project had a card with that title already. The text is as it was.
    """

    card: Card
    moved: list[MovedCard]
    people_left_behind: list[str]
    text_links_left_behind: int

    def to_dict(self) -> dict[str, Any]:
        card = self.card.to_dict()

        moved = []
        for moved_item_data in self.moved:
            moved_item = moved_item_data.to_dict()
            moved.append(moved_item)

        people_left_behind = self.people_left_behind

        text_links_left_behind = self.text_links_left_behind

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card": card,
                "moved": moved,
                "people_left_behind": people_left_behind,
                "text_links_left_behind": text_links_left_behind,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card import Card
        from ..models.moved_card import MovedCard

        d = dict(src_dict)
        card = Card.from_dict(d.pop("card"))

        moved = []
        _moved = d.pop("moved")
        for moved_item_data in _moved:
            moved_item = MovedCard.from_dict(moved_item_data)

            moved.append(moved_item)

        people_left_behind = cast(list[str], d.pop("people_left_behind"))

        text_links_left_behind = d.pop("text_links_left_behind")

        cards_moved = cls(
            card=card,
            moved=moved,
            people_left_behind=people_left_behind,
            text_links_left_behind=text_links_left_behind,
        )

        return cards_moved
