from __future__ import annotations

from collections.abc import Mapping
from typing import (
    TYPE_CHECKING,
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.claim_reference import ClaimReference


T = TypeVar("T", bound="ClaimRelationship")


@_attrs_define
class ClaimRelationship:
    """A relationship from the subject to another object.

    Attributes:
        kind (Literal['reference']): Selects a reference value.
        target (ClaimReference): An object in the enclosing claim's project. Its kind and ID together identify it there.
    """

    kind: Literal["reference"]
    target: ClaimReference

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        target = self.target.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "target": target,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_reference import ClaimReference

        d = dict(src_dict)
        kind = cast(Literal["reference"], d.pop("kind"))
        if kind != "reference":
            raise ValueError(f"kind must match const 'reference', got '{kind}'")

        target = ClaimReference.from_dict(d.pop("target"))

        claim_relationship = cls(
            kind=kind,
            target=target,
        )

        return claim_relationship
