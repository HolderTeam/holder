from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="SearchSnippetRange")


@_attrs_define
class SearchSnippetRange:
    """A matched range in a plain UTF-8 search snippet.

    Attributes:
        start_byte (int): The inclusive byte offset of the match in the snippet.
        end_byte (int): The exclusive byte offset of the match in the snippet.
    """

    start_byte: int
    end_byte: int

    def to_dict(self) -> dict[str, Any]:
        start_byte = self.start_byte

        end_byte = self.end_byte

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "start_byte": start_byte,
                "end_byte": end_byte,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        start_byte = d.pop("start_byte")

        end_byte = d.pop("end_byte")

        search_snippet_range = cls(
            start_byte=start_byte,
            end_byte=end_byte,
        )

        return search_snippet_range
