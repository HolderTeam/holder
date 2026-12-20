from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="Token")


@_attrs_define
class Token:
    """One token of the input text.

    Attributes:
        start (int): Offset of the token's first byte in the UTF-8 input.
        end (int): Offset just past the token's last byte.
        text (str): The token as it appears in the input.
        normalized (str): The token as the scheme compares it. index keeps at most the whole characters within the
            first 32,768 bytes, the most of a term search stores. words gives the word case-folded; stems
            gives it case-folded, then stemmed when the language has a stemmer.
    """

    start: int
    end: int
    text: str
    normalized: str

    def to_dict(self) -> dict[str, Any]:
        start = self.start

        end = self.end

        text = self.text

        normalized = self.normalized

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "start": start,
                "end": end,
                "text": text,
                "normalized": normalized,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        start = d.pop("start")

        end = d.pop("end")

        text = d.pop("text")

        normalized = d.pop("normalized")

        token = cls(
            start=start,
            end=end,
            text=text,
            normalized=normalized,
        )

        return token
