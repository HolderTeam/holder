from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ResourceCredit")


@_attrs_define
class ResourceCredit:
    """A specific entry in the Resource metadata the caller inspected.

    Attributes:
        field (str): The metadata name, such as author.
        index (int): Zero-based position in that field's ordered values.
        text (str): The exact spelling at this position. A change before saving causes a conflict.
    """

    field: str
    index: int
    text: str

    def to_dict(self) -> dict[str, Any]:
        field = self.field

        index = self.index

        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "field": field,
                "index": index,
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        field = d.pop("field")

        index = d.pop("index")

        text = d.pop("text")

        resource_credit = cls(
            field=field,
            index=index,
            text=text,
        )

        return resource_credit
