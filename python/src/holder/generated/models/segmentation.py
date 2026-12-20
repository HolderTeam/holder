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
    """The words and sentences of one input text, in order.

    Attributes:
        segmenter (str): What divided the text: the host's segmenter, such as ICU's, or core's own fallback.
        words (list[Span]): Each word, number or ideograph run; spaces and punctuation between them are left out.
        sentences (list[Span]): Each sentence, without the spaces around it.
    """

    segmenter: str
    words: list[Span]
    sentences: list[Span]

    def to_dict(self) -> dict[str, Any]:
        segmenter = self.segmenter

        words = []
        for words_item_data in self.words:
            words_item = words_item_data.to_dict()
            words.append(words_item)

        sentences = []
        for sentences_item_data in self.sentences:
            sentences_item = sentences_item_data.to_dict()
            sentences.append(sentences_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "segmenter": segmenter,
                "words": words,
                "sentences": sentences,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.span import Span

        d = dict(src_dict)
        segmenter = d.pop("segmenter")

        words = []
        _words = d.pop("words")
        for words_item_data in _words:
            words_item = Span.from_dict(words_item_data)

            words.append(words_item)

        sentences = []
        _sentences = d.pop("sentences")
        for sentences_item_data in _sentences:
            sentences_item = Span.from_dict(sentences_item_data)

            sentences.append(sentences_item)

        segmentation = cls(
            segmenter=segmenter,
            words=words,
            sentences=sentences,
        )

        return segmentation
