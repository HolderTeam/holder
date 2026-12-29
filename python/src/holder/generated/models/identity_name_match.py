from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="IdentityNameMatch")


@_attrs_define
class IdentityNameMatch:
    """The best matching live name or alias, with its original spelling.

    Attributes:
        claim_id (str):
        name (str): The spelling as recorded.
        preferred (bool): Whether this is the selected name claim.
    """

    claim_id: str
    name: str
    preferred: bool

    def to_dict(self) -> dict[str, Any]:
        claim_id = self.claim_id

        name = self.name

        preferred = self.preferred

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "claim_id": claim_id,
                "name": name,
                "preferred": preferred,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        claim_id = d.pop("claim_id")

        name = d.pop("name")

        preferred = d.pop("preferred")

        identity_name_match = cls(
            claim_id=claim_id,
            name=name,
            preferred=preferred,
        )

        return identity_name_match
