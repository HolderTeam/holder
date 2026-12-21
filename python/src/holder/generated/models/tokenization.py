from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.token_scheme import TokenScheme

if TYPE_CHECKING:
    from ..models.span import Span
    from ..models.token import Token


T = TypeVar("T", bound="Tokenization")


@_attrs_define
class Tokenization:
    """The tokens of one input text, in order.

    Attributes:
        scheme (TokenScheme):
        language (None | str): The language the request gave, or null when it gave none and for index, which uses none.
        stemmer (None | str): The code that chose Snowball's stemmer, the language's primary subtag such as en, or null
            when no words were stemmed: for segments and index, and for stems without a language Snowball
            knows.
        stopwords (None | str): The ISO 639-1 code of the stopword list that marked tokens, such as no for nb, or null
            when
            no list applied: for index, and without a language that has one.
        segmenter (None | str): What divided the text, as segment reports it, or null for index, which divides it as
            search does.
        version (int): Holder's version of its schemes, raised whenever their splitting, folding, stemming or
            stopwords change, so stored results can tell they are stale.
        unicode_version (str): The Unicode version core's character data follows, such as 16.0.0.
        tokens (list[Token]): Every token, in input order: for segments and stems, everything but spaces.
        sentences (list[Span] | None): Each sentence, as segment finds them, or null for index.
    """

    scheme: TokenScheme
    language: None | str
    stemmer: None | str
    stopwords: None | str
    segmenter: None | str
    version: int
    unicode_version: str
    tokens: list[Token]
    sentences: list[Span] | None

    def to_dict(self) -> dict[str, Any]:
        scheme = self.scheme.value

        language: None | str
        language = self.language

        stemmer: None | str
        stemmer = self.stemmer

        stopwords: None | str
        stopwords = self.stopwords

        segmenter: None | str
        segmenter = self.segmenter

        version = self.version

        unicode_version = self.unicode_version

        tokens = []
        for tokens_item_data in self.tokens:
            tokens_item = tokens_item_data.to_dict()
            tokens.append(tokens_item)

        sentences: list[dict[str, Any]] | None
        if isinstance(self.sentences, list):
            sentences = []
            for sentences_type_0_item_data in self.sentences:
                sentences_type_0_item = sentences_type_0_item_data.to_dict()
                sentences.append(sentences_type_0_item)

        else:
            sentences = self.sentences

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "scheme": scheme,
                "language": language,
                "stemmer": stemmer,
                "stopwords": stopwords,
                "segmenter": segmenter,
                "version": version,
                "unicode_version": unicode_version,
                "tokens": tokens,
                "sentences": sentences,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.span import Span
        from ..models.token import Token

        d = dict(src_dict)
        scheme = TokenScheme(d.pop("scheme"))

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

        def _parse_segmenter(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        segmenter = _parse_segmenter(d.pop("segmenter"))

        version = d.pop("version")

        unicode_version = d.pop("unicode_version")

        tokens = []
        _tokens = d.pop("tokens")
        for tokens_item_data in _tokens:
            tokens_item = Token.from_dict(tokens_item_data)

            tokens.append(tokens_item)

        def _parse_sentences(data: object) -> list[Span] | None:
            if data is None:
                return data
            try:
                if not isinstance(data, list):
                    raise TypeError()
                sentences_type_0 = []
                _sentences_type_0 = data
                for sentences_type_0_item_data in _sentences_type_0:
                    sentences_type_0_item = Span.from_dict(sentences_type_0_item_data)

                    sentences_type_0.append(sentences_type_0_item)

                return sentences_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(list[Span] | None, data)

        sentences = _parse_sentences(d.pop("sentences"))

        tokenization = cls(
            scheme=scheme,
            language=language,
            stemmer=stemmer,
            stopwords=stopwords,
            segmenter=segmenter,
            version=version,
            unicode_version=unicode_version,
            tokens=tokens,
            sentences=sentences,
        )

        return tokenization
