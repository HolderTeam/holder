from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.milestone_person_role import MilestonePersonRole

T = TypeVar("T", bound="MilestonePerson")


@_attrs_define
class MilestonePerson:
    """One person's role on this particular milestone.

    Attributes:
        identity_id (str):
        role (MilestonePersonRole): A participant has no implied obligation. A responsible person owes the action to the
            person promised_to.
    """

    identity_id: str
    role: MilestonePersonRole

    def to_dict(self) -> dict[str, Any]:
        identity_id = self.identity_id

        role = self.role.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "identity_id": identity_id,
                "role": role,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        identity_id = d.pop("identity_id")

        role = MilestonePersonRole(d.pop("role"))

        milestone_person = cls(
            identity_id=identity_id,
            role=role,
        )

        return milestone_person
