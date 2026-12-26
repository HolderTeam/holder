from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card import Card


T = TypeVar("T", bound="KeptCardVersions")


@_attrs_define
class KeptCardVersions:
    """A card's two versions, each now a card.

    Attributes:
        card (Card): A card, with its content and tags.
        copy_card (Card | None): A new card holding the version that was replaced; null when the new text is what the
            card already had.
    """

    card: Card
    copy_card: Card | None

    def to_dict(self) -> dict[str, Any]:
        from ..models.card import Card

        card = self.card.to_dict()

        copy_card: dict[str, Any] | None
        if isinstance(self.copy_card, Card):
            copy_card = self.copy_card.to_dict()
        else:
            copy_card = self.copy_card

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card": card,
                "copy_card": copy_card,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card import Card

        d = dict(src_dict)
        card = Card.from_dict(d.pop("card"))

        def _parse_copy_card(data: object) -> Card | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                copy_card_type_0 = Card.from_dict(data)

                return copy_card_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(Card | None, data)

        copy_card = _parse_copy_card(d.pop("copy_card"))

        kept_card_versions = cls(
            card=card,
            copy_card=copy_card,
        )

        return kept_card_versions
