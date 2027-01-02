from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.mcp_connection import McpConnection


T = TypeVar("T", bound="IssuedMcpConnection")


@_attrs_define
class IssuedMcpConnection:
    """Keep the token private. Only the named client needs it.

    Attributes:
        connection (McpConnection): Details a person can inspect without seeing the secret again.
        token (str): Bearer credential for the local MCP endpoint only.
    """

    connection: McpConnection
    token: str

    def to_dict(self) -> dict[str, Any]:
        connection = self.connection.to_dict()

        token = self.token

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "connection": connection,
                "token": token,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.mcp_connection import McpConnection

        d = dict(src_dict)
        connection = McpConnection.from_dict(d.pop("connection"))

        token = d.pop("token")

        issued_mcp_connection = cls(
            connection=connection,
            token=token,
        )

        return issued_mcp_connection
