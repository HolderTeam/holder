from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="MyIdentityChoice")


@_attrs_define
class MyIdentityChoice:
    """Confirm, correct or clear the owner's choice without changing earlier claims.

    Attributes:
        expected_identity_id (None | str): The previous choice, or null if none was set.
        identity_id (None | str): An existing person in this project, or null to clear the choice.
    """

    expected_identity_id: None | str
    identity_id: None | str

    def to_dict(self) -> dict[str, Any]:
        expected_identity_id: None | str
        expected_identity_id = self.expected_identity_id

        identity_id: None | str
        identity_id = self.identity_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "expected_identity_id": expected_identity_id,
                "identity_id": identity_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_expected_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        expected_identity_id = _parse_expected_identity_id(
            d.pop("expected_identity_id")
        )

        def _parse_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        identity_id = _parse_identity_id(d.pop("identity_id"))

        my_identity_choice = cls(
            expected_identity_id=expected_identity_id,
            identity_id=identity_id,
        )

        return my_identity_choice
