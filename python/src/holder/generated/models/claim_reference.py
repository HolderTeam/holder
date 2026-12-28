from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.claim_reference_object_type import ClaimReferenceObjectType

T = TypeVar("T", bound="ClaimReference")


@_attrs_define
class ClaimReference:
    """An object in the enclosing claim's project. Its kind and ID together identify it there.

    Attributes:
        object_type (ClaimReferenceObjectType): The kind of object being referenced.
        object_id (str): The object's ID within that kind, preserved even if the object becomes unavailable.
    """

    object_type: ClaimReferenceObjectType
    object_id: str

    def to_dict(self) -> dict[str, Any]:
        object_type = self.object_type.value

        object_id = self.object_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "object_type": object_type,
                "object_id": object_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        object_type = ClaimReferenceObjectType(d.pop("object_type"))

        object_id = d.pop("object_id")

        claim_reference = cls(
            object_type=object_type,
            object_id=object_id,
        )

        return claim_reference
