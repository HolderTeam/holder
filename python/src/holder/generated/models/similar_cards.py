from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.similar_card import SimilarCard


T = TypeVar("T", bound="SimilarCards")


@_attrs_define
class SimilarCards:
    """Cards similar to one card, best first.

    Attributes:
        language (None | str): The primary subtag the cards were tokenised with, or null for none.
        version (int): Holder's version of finding similar cards. Raised when the same cards may give another
            answer.
        live_cards (int): How many live cards the project has, as term statistics report it.
        counted_cards (int): How many of them could be found, and rarity was measured across, as term statistics report
            it.
        complete (bool): Whether every live card was counted and nothing stopped the comparison early. When false,
            ask again. It doesn't promise that no closer card exists.
        cards (list[SimilarCard]): The similar cards, highest score first; equal scores by card ID.
    """

    language: None | str
    version: int
    live_cards: int
    counted_cards: int
    complete: bool
    cards: list[SimilarCard]

    def to_dict(self) -> dict[str, Any]:
        language: None | str
        language = self.language

        version = self.version

        live_cards = self.live_cards

        counted_cards = self.counted_cards

        complete = self.complete

        cards = []
        for cards_item_data in self.cards:
            cards_item = cards_item_data.to_dict()
            cards.append(cards_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "version": version,
                "live_cards": live_cards,
                "counted_cards": counted_cards,
                "complete": complete,
                "cards": cards,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.similar_card import SimilarCard

        d = dict(src_dict)

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        version = d.pop("version")

        live_cards = d.pop("live_cards")

        counted_cards = d.pop("counted_cards")

        complete = d.pop("complete")

        cards = []
        _cards = d.pop("cards")
        for cards_item_data in _cards:
            cards_item = SimilarCard.from_dict(cards_item_data)

            cards.append(cards_item)

        similar_cards = cls(
            language=language,
            version=version,
            live_cards=live_cards,
            counted_cards=counted_cards,
            complete=complete,
            cards=cards,
        )

        return similar_cards
