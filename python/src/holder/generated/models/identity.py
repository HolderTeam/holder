from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="Identity")


@_attrs_define
class Identity:
    """A person a project refers to, whether or not they use Holder.

    Attributes:
        project_id (str):
        identity_id (str):
        created_at (int): When the project created this record.
        preferred_name_claim_id (None | str): The chosen known_as claim for this person, or null if none is chosen.
            Other names are aliases.
    """

    project_id: str
    identity_id: str
    created_at: int
    preferred_name_claim_id: None | str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        identity_id = self.identity_id

        created_at = self.created_at

        preferred_name_claim_id: None | str
        preferred_name_claim_id = self.preferred_name_claim_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "identity_id": identity_id,
                "created_at": created_at,
                "preferred_name_claim_id": preferred_name_claim_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        identity_id = d.pop("identity_id")

        created_at = d.pop("created_at")

        def _parse_preferred_name_claim_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        preferred_name_claim_id = _parse_preferred_name_claim_id(
            d.pop("preferred_name_claim_id")
        )

        identity = cls(
            project_id=project_id,
            identity_id=identity_id,
            created_at=created_at,
            preferred_name_claim_id=preferred_name_claim_id,
        )

        return identity
