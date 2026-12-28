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

T = TypeVar("T", bound="ClaimFrom")


@_attrs_define
class ClaimFrom:
    """A period with a known beginning and possibly a known length.

    Attributes:
        kind (Literal['from']): Selects a period with a known start.
        valid_from (int): The first second for which the assertion applies.
        duration_seconds (int | None): The length of the period in seconds, or null if its end is unknown.
    """

    kind: Literal["from"]
    valid_from: int
    duration_seconds: int | None

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        valid_from = self.valid_from

        duration_seconds: int | None
        duration_seconds = self.duration_seconds

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "valid_from": valid_from,
                "duration_seconds": duration_seconds,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = cast(Literal["from"], d.pop("kind"))
        if kind != "from":
            raise ValueError(f"kind must match const 'from', got '{kind}'")

        valid_from = d.pop("valid_from")

        def _parse_duration_seconds(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        duration_seconds = _parse_duration_seconds(d.pop("duration_seconds"))

        claim_from = cls(
            kind=kind,
            valid_from=valid_from,
            duration_seconds=duration_seconds,
        )

        return claim_from
