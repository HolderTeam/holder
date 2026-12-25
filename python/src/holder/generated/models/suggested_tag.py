from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.suggested_tag_found_by import SuggestedTagFoundBy

if TYPE_CHECKING:
    from ..models.card_summary import CardSummary
    from ..models.span import Span


T = TypeVar("T", bound="SuggestedTag")


@_attrs_define
class SuggestedTag:
    """A tag the project already uses that the card's text mentions, or that similar cards carry.

    Attributes:
        tag (str):
        found_by (SuggestedTagFoundBy): How it was found: vocabulary, by matching the card's words against the project's
            tags;
            similar, only because similar cards carry it.
        exact (bool): Whether the words matched as written, ignoring case; false when only their stems did, or
            the card doesn't mention it.
        score (float): How strongly the card mentions it, below 1; 0 when it doesn't.
        title (list[Span]): Where the card's title mentions it, in order.
        body (list[Span]): Where the card's body mentions it, in order.
        similar_cards (list[CardSummary]): The similar cards that carry it, most similar first, when enough do to count
            for the tag;
            otherwise empty. Never empty when found_by is similar.
    """

    tag: str
    found_by: SuggestedTagFoundBy
    exact: bool
    score: float
    title: list[Span]
    body: list[Span]
    similar_cards: list[CardSummary]

    def to_dict(self) -> dict[str, Any]:
        tag = self.tag

        found_by = self.found_by.value

        exact = self.exact

        score = self.score

        title = []
        for title_item_data in self.title:
            title_item = title_item_data.to_dict()
            title.append(title_item)

        body = []
        for body_item_data in self.body:
            body_item = body_item_data.to_dict()
            body.append(body_item)

        similar_cards = []
        for similar_cards_item_data in self.similar_cards:
            similar_cards_item = similar_cards_item_data.to_dict()
            similar_cards.append(similar_cards_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "tag": tag,
                "found_by": found_by,
                "exact": exact,
                "score": score,
                "title": title,
                "body": body,
                "similar_cards": similar_cards,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_summary import CardSummary
        from ..models.span import Span

        d = dict(src_dict)
        tag = d.pop("tag")

        found_by = SuggestedTagFoundBy(d.pop("found_by"))

        exact = d.pop("exact")

        score = d.pop("score")

        title = []
        _title = d.pop("title")
        for title_item_data in _title:
            title_item = Span.from_dict(title_item_data)

            title.append(title_item)

        body = []
        _body = d.pop("body")
        for body_item_data in _body:
            body_item = Span.from_dict(body_item_data)

            body.append(body_item)

        similar_cards = []
        _similar_cards = d.pop("similar_cards")
        for similar_cards_item_data in _similar_cards:
            similar_cards_item = CardSummary.from_dict(similar_cards_item_data)

            similar_cards.append(similar_cards_item)

        suggested_tag = cls(
            tag=tag,
            found_by=found_by,
            exact=exact,
            score=score,
            title=title,
            body=body,
            similar_cards=similar_cards,
        )

        return suggested_tag
