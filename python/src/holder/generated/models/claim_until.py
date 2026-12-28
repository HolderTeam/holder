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

T = TypeVar("T", bound="ClaimUntil")


@_attrs_define
class ClaimUntil:
    """A period whose end alone is known.

    Attributes:
        kind (Literal['until']): Selects a period with only a known end.
        valid_until (int): The first second for which the assertion no longer applies.
    """

    kind: Literal["until"]
    valid_until: int

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        valid_until = self.valid_until

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "valid_until": valid_until,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = cast(Literal["until"], d.pop("kind"))
        if kind != "until":
            raise ValueError(f"kind must match const 'until', got '{kind}'")

        valid_until = d.pop("valid_until")

        claim_until = cls(
            kind=kind,
            valid_until=valid_until,
        )

        return claim_until
