from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GeneratedPassword")


@_attrs_define
class GeneratedPassword:
    """A password Core made up.

    Attributes:
        password (str): Six ordinary words in lower case, with a space between each. Nothing keeps a copy, so show it to
            the user.
    """

    password: str

    def to_dict(self) -> dict[str, Any]:
        password = self.password

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "password": password,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        password = d.pop("password")

        generated_password = cls(
            password=password,
        )

        return generated_password
