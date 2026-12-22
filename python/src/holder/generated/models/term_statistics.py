from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.term_statistic import TermStatistic


T = TypeVar("T", bound="TermStatistics")


@_attrs_define
class TermStatistics:
    """Word and number counts across a project's live cards, by their stems scheme forms.

    Attributes:
        language (None | str): The primary subtag the cards were tokenised with, or null for none.
        segmenter (str): What divided the text, as tokenize reports it.
        stemmer (None | str): The stemmer used, as tokenize reports it, or null when there was none.
        version (int): Holder's version of its schemes, as tokenize reports it.
        unicode_version (str): The Unicode version core's character data follows.
        live_cards (int): How many live cards the project has.
        counted_cards (int): How many of them the totals describe. Every total covers exactly these cards.
        distinct_terms (int): How many different terms the counted cards hold.
        occurrences (int): How many terms the counted cards hold altogether.
        complete (bool): Whether every live card was counted as it stands. False when counting ran out of time or a
            card changed meanwhile: ask again to count the rest, and until then a zero may only mean not
            counted yet. While cards that have left, such as trashed ones, are still being removed, every
            count is zero: the counted cards are always live ones.
        terms (list[TermStatistic]): Each term asked for, in the same order.
    """

    language: None | str
    segmenter: str
    stemmer: None | str
    version: int
    unicode_version: str
    live_cards: int
    counted_cards: int
    distinct_terms: int
    occurrences: int
    complete: bool
    terms: list[TermStatistic]

    def to_dict(self) -> dict[str, Any]:
        language: None | str
        language = self.language

        segmenter = self.segmenter

        stemmer: None | str
        stemmer = self.stemmer

        version = self.version

        unicode_version = self.unicode_version

        live_cards = self.live_cards

        counted_cards = self.counted_cards

        distinct_terms = self.distinct_terms

        occurrences = self.occurrences

        complete = self.complete

        terms = []
        for terms_item_data in self.terms:
            terms_item = terms_item_data.to_dict()
            terms.append(terms_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "segmenter": segmenter,
                "stemmer": stemmer,
                "version": version,
                "unicode_version": unicode_version,
                "live_cards": live_cards,
                "counted_cards": counted_cards,
                "distinct_terms": distinct_terms,
                "occurrences": occurrences,
                "complete": complete,
                "terms": terms,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.term_statistic import TermStatistic

        d = dict(src_dict)

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        segmenter = d.pop("segmenter")

        def _parse_stemmer(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        stemmer = _parse_stemmer(d.pop("stemmer"))

        version = d.pop("version")

        unicode_version = d.pop("unicode_version")

        live_cards = d.pop("live_cards")

        counted_cards = d.pop("counted_cards")

        distinct_terms = d.pop("distinct_terms")

        occurrences = d.pop("occurrences")

        complete = d.pop("complete")

        terms = []
        _terms = d.pop("terms")
        for terms_item_data in _terms:
            terms_item = TermStatistic.from_dict(terms_item_data)

            terms.append(terms_item)

        term_statistics = cls(
            language=language,
            segmenter=segmenter,
            stemmer=stemmer,
            version=version,
            unicode_version=unicode_version,
            live_cards=live_cards,
            counted_cards=counted_cards,
            distinct_terms=distinct_terms,
            occurrences=occurrences,
            complete=complete,
            terms=terms,
        )

        return term_statistics
