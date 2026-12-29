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
        spelling_variant (bool): True if matching required ignoring Latin accents or treating straight and curly
            apostrophes alike.
    """

    claim_id: str
    name: str
    preferred: bool
    spelling_variant: bool

    def to_dict(self) -> dict[str, Any]:
        claim_id = self.claim_id

        name = self.name

        preferred = self.preferred

        spelling_variant = self.spelling_variant

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "claim_id": claim_id,
                "name": name,
                "preferred": preferred,
                "spelling_variant": spelling_variant,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        claim_id = d.pop("claim_id")

        name = d.pop("name")

        preferred = d.pop("preferred")

        spelling_variant = d.pop("spelling_variant")

        identity_name_match = cls(
            claim_id=claim_id,
            name=name,
            preferred=preferred,
            spelling_variant=spelling_variant,
        )

        return identity_name_match
