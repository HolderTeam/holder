from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="SegmentRequest")


@_attrs_define
class SegmentRequest:
    """Text to divide into tokens and sentences.

    Attributes:
        text (str): The text to divide.
        language (None | str): The text's language, or null to divide it without one. Required: the caller chooses.
    """

    text: str
    language: None | str

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        language: None | str
        language = self.language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "language": language,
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

        segment_request = cls(
            text=text,
            language=language,
        )

        return segment_request
