from __future__ import annotations

from collections.abc import Mapping
from typing import (
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TokenizeRequest")


@_attrs_define
class TokenizeRequest:
    """Text to split into tokens, and how.

    Attributes:
        text (str): The text to split.
        language (None | str): The text's language, or null to process it without one. Required: the caller chooses.
        scheme (Literal['index']):
    """

    text: str
    language: None | str
    scheme: Literal["index"]

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        language: None | str
        language = self.language

        scheme = self.scheme

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "language": language,
                "scheme": scheme,
            }
        )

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

        scheme = cast(Literal["index"], d.pop("scheme"))
        if scheme != "index":
            raise ValueError(f"scheme must match const 'index', got '{scheme}'")

        tokenize_request = cls(
            text=text,
            language=language,
            scheme=scheme,
        )

        return tokenize_request
