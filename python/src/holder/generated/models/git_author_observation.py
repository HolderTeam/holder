from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitAuthorObservation")


@_attrs_define
class GitAuthorObservation:
    """The original Git author on one commit reachable from this project's HEAD.

    Attributes:
        oid (str): Full commit ID for checking the evidence.
        name (str): Name from the author field, preserving the recorded spelling.
        email (str): Address from the author field. A no-reply address does not establish a service login.
        authored_at (int): Author time in Unix seconds. Use this time when resolving this observation.
    """

    oid: str
    name: str
    email: str
    authored_at: int

    def to_dict(self) -> dict[str, Any]:
        oid = self.oid

        name = self.name

        email = self.email

        authored_at = self.authored_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "oid": oid,
                "name": name,
                "email": email,
                "authored_at": authored_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        oid = d.pop("oid")

        name = d.pop("name")

        email = d.pop("email")

        authored_at = d.pop("authored_at")

        git_author_observation = cls(
            oid=oid,
            name=name,
            email=email,
            authored_at=authored_at,
        )

        return git_author_observation
