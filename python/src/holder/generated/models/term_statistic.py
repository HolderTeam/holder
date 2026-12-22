from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TermStatistic")


@_attrs_define
class TermStatistic:
    """How often one term occurs across the counted cards.

    Attributes:
        term (str): The term asked for.
        cards (int): How many counted cards contain it, 0 when none do.
        occurrences (int): How many times it occurs in them altogether.
    """

    term: str
    cards: int
    occurrences: int

    def to_dict(self) -> dict[str, Any]:
        term = self.term

        cards = self.cards

        occurrences = self.occurrences

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "term": term,
                "cards": cards,
                "occurrences": occurrences,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        term = d.pop("term")

        cards = d.pop("cards")

        occurrences = d.pop("occurrences")

        term_statistic = cls(
            term=term,
            cards=cards,
            occurrences=occurrences,
        )

        return term_statistic
