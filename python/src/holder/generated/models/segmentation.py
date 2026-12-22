from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.span import Span


T = TypeVar("T", bound="Segmentation")


@_attrs_define
class Segmentation:
    """The tokens and sentences of one input text, in order.

    Attributes:
        segmenter (str): What divided the text: the host's segmenter, such as ICU's, or core's own fallback.
        tokens (list[Span]): Every run of the text that isn't whitespace: each word, number, punctuation mark, symbol
            and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a token becomes a token
            of its own, as does a punctuation mark beside it. Only whitespace lies between them. Emoji and
            symbols beside a word are tokens of their own, as in "shoes" and "❤️", or "#" and "hashtag":
            a card's tags come from its tag operations, not from here. So are numbers words don't hold,
            such as ², ½ and ①.
        sentences (list[Span]): Each sentence, without the spaces around it.
    """

    segmenter: str
    tokens: list[Span]
    sentences: list[Span]

    def to_dict(self) -> dict[str, Any]:
        segmenter = self.segmenter

        tokens = []
        for tokens_item_data in self.tokens:
            tokens_item = tokens_item_data.to_dict()
            tokens.append(tokens_item)

        sentences = []
        for sentences_item_data in self.sentences:
            sentences_item = sentences_item_data.to_dict()
            sentences.append(sentences_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "segmenter": segmenter,
                "tokens": tokens,
                "sentences": sentences,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.span import Span

        d = dict(src_dict)
        segmenter = d.pop("segmenter")

        tokens = []
        _tokens = d.pop("tokens")
        for tokens_item_data in _tokens:
            tokens_item = Span.from_dict(tokens_item_data)

            tokens.append(tokens_item)

        sentences = []
        _sentences = d.pop("sentences")
        for sentences_item_data in _sentences:
            sentences_item = Span.from_dict(sentences_item_data)

            sentences.append(sentences_item)

        segmentation = cls(
            segmenter=segmenter,
            tokens=tokens,
            sentences=sentences,
        )

        return segmentation
