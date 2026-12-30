from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="HomeInvitationNumber")


@_attrs_define
class HomeInvitationNumber:
    """The number the new device shows.

    Attributes:
        number (str): Its six digits, and nothing else.
    """

    number: str

    def to_dict(self) -> dict[str, Any]:
        number = self.number

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "number": number,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        number = d.pop("number")

        home_invitation_number = cls(
            number=number,
        )

        return home_invitation_number
