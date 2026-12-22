from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.keyphrase import Keyphrase


T = TypeVar("T", bound="Keyphrases")


@_attrs_define
class Keyphrases:
    """The best phrases of one input text, best first.

    Attributes:
        language (None | str): The language the request gave.
        stemmer (None | str): The code that chose the stemmer keys use, as tokenize's stems scheme reports it.
        stopwords (None | str): The stopword list phrases may not begin or end with, as tokenize's stems scheme reports
            it.
        segmenter (str): What divided the text, as segment reports it.
        version (int): Holder's version of keyphrase extraction, raised whenever its candidates, scoring or
            merging change.
        text_version (int): The version of the stems scheme keys come from, as tokenize reports it.
        unicode_version (str): The Unicode version core's character data follows, such as 16.0.0.
        keyphrases (list[Keyphrase]): The phrases, best first; equal scores in text order.
    """

    language: None | str
    stemmer: None | str
    stopwords: None | str
    segmenter: str
    version: int
    text_version: int
    unicode_version: str
    keyphrases: list[Keyphrase]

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
                "keyphrases": keyphrases,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.keyphrase import Keyphrase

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

        keyphrases = []
        _keyphrases = d.pop("keyphrases")
        for keyphrases_item_data in _keyphrases:
            keyphrases_item = Keyphrase.from_dict(keyphrases_item_data)

            keyphrases.append(keyphrases_item)

        keyphrases = cls(
            language=language,
            stemmer=stemmer,
            stopwords=stopwords,
            segmenter=segmenter,
            version=version,
            text_version=text_version,
            unicode_version=unicode_version,
            keyphrases=keyphrases,
        )

        return keyphrases
