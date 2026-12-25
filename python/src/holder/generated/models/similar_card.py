from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card_summary import CardSummary


T = TypeVar("T", bound="SimilarCard")


@_attrs_define
class SimilarCard:
    """Another live card in the project that shares telling words with the card.

    Attributes:
        card (CardSummary): Just enough to name a card, as in a reference or a backlink.
        score (float): How similar the two cards' words are, above 0 and at most 1: the cosine of their word
            counts, rarer words weighing more. The same whichever of the two is asked about.
        shared (list[str]): Up to five words the two share, as the card asked about writes them, those that counted most
            first. Never only stopwords.
    """

    card: CardSummary
    score: float
    shared: list[str]

    def to_dict(self) -> dict[str, Any]:
        card = self.card.to_dict()

        score = self.score

        shared = self.shared

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card": card,
                "score": score,
                "shared": shared,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_summary import CardSummary

        d = dict(src_dict)
        card = CardSummary.from_dict(d.pop("card"))

        score = d.pop("score")

        shared = cast(list[str], d.pop("shared"))

        similar_card = cls(
            card=card,
            score=score,
            shared=shared,
        )

        return similar_card
