from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="PreferredName")


@_attrs_define
class PreferredName:
    """Select a display name only if the previous choice is still current.

    Attributes:
        expected_claim_id (None | str): The preferred claim ID last read, or null if none was chosen.
        claim_id (None | str): A live known_as claim about this person, or null to clear the choice.
    """

    expected_claim_id: None | str
    claim_id: None | str

    def to_dict(self) -> dict[str, Any]:
        expected_claim_id: None | str
        expected_claim_id = self.expected_claim_id

        claim_id: None | str
        claim_id = self.claim_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "expected_claim_id": expected_claim_id,
                "claim_id": claim_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_expected_claim_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        expected_claim_id = _parse_expected_claim_id(d.pop("expected_claim_id"))

        def _parse_claim_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        claim_id = _parse_claim_id(d.pop("claim_id"))

        preferred_name = cls(
            expected_claim_id=expected_claim_id,
            claim_id=claim_id,
        )

        return preferred_name
