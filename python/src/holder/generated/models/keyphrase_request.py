from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.text_format import TextFormat
from ..types import UNSET, Unset

T = TypeVar("T", bound="KeyphraseRequest")


@_attrs_define
class KeyphraseRequest:
    """Text to find keyphrases in, and how many.

    Attributes:
        text (str): The text to read.
        language (None | str): The text's language, or null to read it without one. Required: the caller chooses.
        format_ (TextFormat):
        limit (int | Unset): The most phrases to return. Default: 10.
        max_words (int | Unset): The most words in a phrase. Default: 3.
    """

    text: str
    language: None | str
    format_: TextFormat
    limit: int | Unset = 10
    max_words: int | Unset = 3

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        language: None | str
        language = self.language

        format_ = self.format_.value

        limit = self.limit

        max_words = self.max_words

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "language": language,
                "format": format_,
            }
        )
        if limit is not UNSET:
            field_dict["limit"] = limit
        if max_words is not UNSET:
            field_dict["max_words"] = max_words

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        text = d.pop("text")

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        format_ = TextFormat(d.pop("format"))

        limit = d.pop("limit", UNSET)

        max_words = d.pop("max_words", UNSET)

        keyphrase_request = cls(
            text=text,
            language=language,
            format_=format_,
            limit=limit,
            max_words=max_words,
        )

        return keyphrase_request
