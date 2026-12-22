from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card_keyphrase import CardKeyphrase


T = TypeVar("T", bound="CardKeyphrases")


@_attrs_define
class CardKeyphrases:
    """The best phrases of one card, best first.

    Attributes:
        language (None | str): The primary subtag the card and the project's cards were tokenised with, or null for
            none.
        stemmer (None | str): The code that chose the stemmer keys use, as tokenize's stems scheme reports it.
        stopwords (None | str): The stopword list phrases may not begin or end with, as tokenize's stems scheme reports
            it.
        segmenter (str): What divided the text, as segment reports it.
        version (int): Holder's version of keyphrase extraction, as extract_keyphrases reports it.
        text_version (int): The version of the stems scheme keys come from, as tokenize reports it.
        unicode_version (str): The Unicode version core's character data follows.
        live_cards (int): How many live cards the project has, as term statistics report it.
        counted_cards (int): How many of them rarity was measured across, as term statistics report it.
        complete (bool): Whether every live card was counted, as term statistics report it. When false, ask again for
            rarity across more of the project.
        keyphrases (list[CardKeyphrase]): The phrases, best first; equal scores in text order.
    """

    language: None | str
    stemmer: None | str
    stopwords: None | str
    segmenter: str
    version: int
    text_version: int
    unicode_version: str
    live_cards: int
    counted_cards: int
    complete: bool
    keyphrases: list[CardKeyphrase]

    def to_dict(self) -> dict[str, Any]:
        language: None | str
        language = self.language

        stemmer: None | str
        stemmer = self.stemmer

        stopwords: None | str
        stopwords = self.stopwords

        segmenter = self.segmenter

        version = self.version

        text_version = self.text_version

        unicode_version = self.unicode_version

        live_cards = self.live_cards

        counted_cards = self.counted_cards

        complete = self.complete

        keyphrases = []
        for keyphrases_item_data in self.keyphrases:
            keyphrases_item = keyphrases_item_data.to_dict()
            keyphrases.append(keyphrases_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "stemmer": stemmer,
                "stopwords": stopwords,
                "segmenter": segmenter,
                "version": version,
                "text_version": text_version,
                "unicode_version": unicode_version,
                "live_cards": live_cards,
                "counted_cards": counted_cards,
                "complete": complete,
                "keyphrases": keyphrases,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_keyphrase import CardKeyphrase

        d = dict(src_dict)

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        def _parse_stemmer(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        stemmer = _parse_stemmer(d.pop("stemmer"))

        def _parse_stopwords(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        stopwords = _parse_stopwords(d.pop("stopwords"))

        segmenter = d.pop("segmenter")

        version = d.pop("version")

        text_version = d.pop("text_version")

        unicode_version = d.pop("unicode_version")

        live_cards = d.pop("live_cards")

        counted_cards = d.pop("counted_cards")

        complete = d.pop("complete")

        keyphrases = []
        _keyphrases = d.pop("keyphrases")
        for keyphrases_item_data in _keyphrases:
            keyphrases_item = CardKeyphrase.from_dict(keyphrases_item_data)

            keyphrases.append(keyphrases_item)

        card_keyphrases = cls(
            language=language,
            stemmer=stemmer,
            stopwords=stopwords,
            segmenter=segmenter,
            version=version,
            text_version=text_version,
            unicode_version=unicode_version,
            live_cards=live_cards,
            counted_cards=counted_cards,
            complete=complete,
            keyphrases=keyphrases,
        )

        return card_keyphrases
