from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="NewMcpConnection")


@_attrs_define
class NewMcpConnection:
    """A named read-only connection to exactly one local project.

    Attributes:
        name (str): A label chosen by the person granting access.
        project_id (str): The exact project ID, independent of the project's display name.
        expires_in_seconds (int | None): Seconds of access, from 1 to 31536000. Explicit null allows access until
            revoked.
    """

    name: str
    project_id: str
    expires_in_seconds: int | None

    def to_dict(self) -> dict[str, Any]:
        name = self.name

        project_id = self.project_id

        expires_in_seconds: int | None
        expires_in_seconds = self.expires_in_seconds

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "name": name,
                "project_id": project_id,
                "expires_in_seconds": expires_in_seconds,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        name = d.pop("name")

        project_id = d.pop("project_id")

        def _parse_expires_in_seconds(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        expires_in_seconds = _parse_expires_in_seconds(d.pop("expires_in_seconds"))

        new_mcp_connection = cls(
            name=name,
            project_id=project_id,
            expires_in_seconds=expires_in_seconds,
        )

        return new_mcp_connection
