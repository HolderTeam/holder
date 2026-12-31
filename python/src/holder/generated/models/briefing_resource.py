from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="BriefingResource")


@_attrs_define
class BriefingResource:
    """One unwithdrawn assertion about a person and a Resource, including correspondence.

    Attributes:
        resource_id (str):
        label (str): The Resource label.
        claim_id (str):
        role (str): The recorded relationship property, such as sender or recipient.
        updated_at (int): When the Resource changed. Delivery and reading status are unknown.
    """

    resource_id: str
    label: str
    claim_id: str
    role: str
    updated_at: int

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        claim_id = self.claim_id

        role = self.role

        updated_at = self.updated_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "label": label,
                "claim_id": claim_id,
                "role": role,
                "updated_at": updated_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        claim_id = d.pop("claim_id")

        role = d.pop("role")

        updated_at = d.pop("updated_at")

        briefing_resource = cls(
            resource_id=resource_id,
            label=label,
            claim_id=claim_id,
            role=role,
            updated_at=updated_at,
        )

        return briefing_resource
