from __future__ import annotations

from collections.abc import Mapping
from typing import (
    TYPE_CHECKING,
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card_summary import CardSummary
    from ..models.span import Span


T = TypeVar("T", bound="SuggestedLink")


@_attrs_define
class SuggestedLink:
    """Another live card in the project whose title the card's text mentions.

    Attributes:
        card (CardSummary): Just enough to name a card, as in a reference or a backlink.
        ambiguous (bool): Whether another live card in the project has the same title, ignoring case: show where
            each one is before linking.
        found_by (Literal['vocabulary']): How it was found: vocabulary, by matching the card's words against the
            project's titles.
        exact (bool): Whether the words matched as written, ignoring case; false when only their stems did.
        score (float): How strongly the card mentions it, above 0 and below 1. For ordering within one result:
            exact matches come first, then by score.
        title (list[Span]): Where the card's title mentions it, in order.
        body (list[Span]): Where the card's body mentions it, in order.
    """

    card: CardSummary
    ambiguous: bool
    found_by: Literal["vocabulary"]
    exact: bool
    score: float
    title: list[Span]
    body: list[Span]

    def to_dict(self) -> dict[str, Any]:
        card = self.card.to_dict()

        ambiguous = self.ambiguous

        found_by = self.found_by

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

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card": card,
                "ambiguous": ambiguous,
                "found_by": found_by,
                "exact": exact,
                "score": score,
                "title": title,
                "body": body,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_summary import CardSummary
        from ..models.span import Span

        d = dict(src_dict)
        card = CardSummary.from_dict(d.pop("card"))

        ambiguous = d.pop("ambiguous")

        found_by = cast(Literal["vocabulary"], d.pop("found_by"))
        if found_by != "vocabulary":
            raise ValueError(
                f"found_by must match const 'vocabulary', got '{found_by}'"
            )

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

        suggested_link = cls(
            card=card,
            ambiguous=ambiguous,
            found_by=found_by,
            exact=exact,
            score=score,
            title=title,
            body=body,
        )

        return suggested_link
