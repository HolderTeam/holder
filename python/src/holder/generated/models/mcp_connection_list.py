from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.mcp_connection import McpConnection


T = TypeVar("T", bound="McpConnectionList")


@_attrs_define
class McpConnectionList:
    """Active connections on this computer, oldest first.

    Attributes:
        connections (list[McpConnection]): Connections that have not expired or been revoked.
    """

    connections: list[McpConnection]

    def to_dict(self) -> dict[str, Any]:
        connections = []
        for connections_item_data in self.connections:
            connections_item = connections_item_data.to_dict()
            connections.append(connections_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "connections": connections,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.mcp_connection import McpConnection

        d = dict(src_dict)
        connections = []
        _connections = d.pop("connections")
        for connections_item_data in _connections:
            connections_item = McpConnection.from_dict(connections_item_data)

            connections.append(connections_item)

        mcp_connection_list = cls(
            connections=connections,
        )

        return mcp_connection_list
