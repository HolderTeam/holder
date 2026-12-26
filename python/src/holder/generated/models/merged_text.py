from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="MergedText")


@_attrs_define
class MergedText:
    """Two edits of one text, merged.

    Attributes:
        text (None | str): The text with both edits; null when they clash, changing the same lines or lines next to each
            other.
    """

    text: None | str

    def to_dict(self) -> dict[str, Any]:
        text: None | str
        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_text(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        text = _parse_text(d.pop("text"))

        merged_text = cls(
            text=text,
        )

        return merged_text
