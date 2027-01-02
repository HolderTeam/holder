from __future__ import annotations

from collections.abc import Mapping
from typing import (
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="McpConnection")


@_attrs_define
class McpConnection:
    """Details a person can inspect without seeing the secret again.

    Attributes:
        connection_id (str): Stable ID to use for revocation, even if two clients have the same name.
        name (str): Label supplied when granting access.
        project_id (str): The only project this client can read.
        access (Literal['read_only']): The operations available to this client.
        created_at (int): Unix seconds.
        expires_at (int | None): Unix seconds. Null means until revoked.
    """

    connection_id: str
    name: str
    project_id: str
    access: Literal["read_only"]
    created_at: int
    expires_at: int | None

    def to_dict(self) -> dict[str, Any]:
        connection_id = self.connection_id

        name = self.name

        project_id = self.project_id

        access = self.access

        created_at = self.created_at

        expires_at: int | None
        expires_at = self.expires_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "connection_id": connection_id,
                "name": name,
                "project_id": project_id,
                "access": access,
                "created_at": created_at,
                "expires_at": expires_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        connection_id = d.pop("connection_id")

        name = d.pop("name")

        project_id = d.pop("project_id")

        access = cast(Literal["read_only"], d.pop("access"))
        if access != "read_only":
            raise ValueError(f"access must match const 'read_only', got '{access}'")

        created_at = d.pop("created_at")

        def _parse_expires_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        expires_at = _parse_expires_at(d.pop("expires_at"))

        mcp_connection = cls(
            connection_id=connection_id,
            name=name,
            project_id=project_id,
            access=access,
            created_at=created_at,
            expires_at=expires_at,
        )

        return mcp_connection
