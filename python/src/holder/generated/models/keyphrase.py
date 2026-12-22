from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.span import Span


T = TypeVar("T", bound="Keyphrase")


@_attrs_define
class Keyphrase:
    """One phrase that says what the text is about.

    Attributes:
        text (str): The phrase as written most often, its words joined by single spaces: what to show people,
            never a stem.
        key (str): The phrase's words as tokenize's stems scheme normalises them, joined by single spaces:
            the same for "Search indexes" and "search index", and comparable with term statistics.
        score (float): How well the phrase describes the text, above 0 and below 1, higher being better.
            Comparable within one result, not across texts.
        occurrences (list[Span]): Where the phrase occurs, in text order, from its first word's start to its last word's
            end.
    """

    text: str
    key: str
    score: float
    occurrences: list[Span]

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        key = self.key

        score = self.score

        occurrences = []
        for occurrences_item_data in self.occurrences:
            occurrences_item = occurrences_item_data.to_dict()
            occurrences.append(occurrences_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "key": key,
                "score": score,
                "occurrences": occurrences,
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

        occurrences = []
        _occurrences = d.pop("occurrences")
        for occurrences_item_data in _occurrences:
            occurrences_item = Span.from_dict(occurrences_item_data)

            occurrences.append(occurrences_item)

        keyphrase = cls(
            text=text,
            key=key,
            score=score,
            occurrences=occurrences,
        )

        return keyphrase
