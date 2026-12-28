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

T = TypeVar("T", bound="ClaimText")


@_attrs_define
class ClaimText:
    """A literal spelling, such as a name or email address.

    Attributes:
        kind (Literal['text']): Selects a text value.
        text (str): The text as recorded, retaining the original spelling.
    """

    kind: Literal["text"]
    text: str

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = cast(Literal["text"], d.pop("kind"))
        if kind != "text":
            raise ValueError(f"kind must match const 'text', got '{kind}'")

        text = d.pop("text")

        claim_text = cls(
            kind=kind,
            text=text,
        )

        return claim_text
