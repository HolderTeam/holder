from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.span import Span


T = TypeVar("T", bound="CardKeyphrase")


@_attrs_define
class CardKeyphrase:
    """One phrase that says what a card is about.

    Attributes:
        text (str): The phrase as written most often, its words joined by single spaces: what to show people,
            never a stem.
        key (str): The phrase's words as tokenize's stems scheme normalises them, joined by single spaces.
        score (float): How well the phrase describes the card, above 0 and below 1, higher being better.
            Comparable within one result, not across cards.
        title (list[Span]): Where the phrase occurs in the card's title, in order.
        body (list[Span]): Where the phrase occurs in the card's body, in order.
    """

    text: str
    key: str
    score: float
    title: list[Span]
    body: list[Span]

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        key = self.key

        score = self.score

        title = []
        for title_item_data in self.title:
            title_item = title_item_data.to_dict()
            title.append(title_item)

        body = []
        for body_item_data in self.body:
            body_item = body_item_data.to_dict()
            body.append(body_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "key": key,
                "score": score,
                "title": title,
                "body": body,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.span import Span

        d = dict(src_dict)
        text = d.pop("text")

        key = d.pop("key")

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

        card_keyphrase = cls(
            text=text,
            key=key,
            score=score,
            title=title,
            body=body,
        )

        return card_keyphrase
