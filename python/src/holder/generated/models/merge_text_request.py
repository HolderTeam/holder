from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="MergeTextRequest")


@_attrs_define
class MergeTextRequest:
    """Two edits of one text, and the text both started from.

    Attributes:
        base (str): The text both edits started from.
        mine (str): One edit.
        theirs (str): The other edit.
    """

    base: str
    mine: str
    theirs: str

    def to_dict(self) -> dict[str, Any]:
        base = self.base

        mine = self.mine

        theirs = self.theirs

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "base": base,
                "mine": mine,
                "theirs": theirs,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        base = d.pop("base")

        mine = d.pop("mine")

        theirs = d.pop("theirs")

        merge_text_request = cls(
            base=base,
            mine=mine,
            theirs=theirs,
        )

        return merge_text_request
