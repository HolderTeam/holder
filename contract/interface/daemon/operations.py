"""Daemon operations."""

from typing import Annotated, Literal

from fastapi import Body, Path

from authoring import Contract
from authoring.routes import ErrorResponse

from .connections import IssuedMcpConnection, McpConnectionList, NewMcpConnection
from .models import AliveResponse, ByeResponse, HealthResponse


def register(contract: Contract) -> None:
    @contract.route("GET", "/alive", core=False, public=True, raw_media_type="application/json")
    def get_alive() -> AliveResponse:
        """Liveness check returning JSON, unauthenticated."""


    @contract.route("GET", "/ping", core=False, public=True, raw_media_type="text/plain")
    def get_ping() -> Literal["pong"]:
        """Liveness check returning plain text, unauthenticated."""


    @contract.route("GET", "/health", core=False, raw_media_type="application/json")
    def get_health() -> HealthResponse:
        """Health check."""


    @contract.route("POST", "/bye", core=False, raw_media_type="application/json")
    def post_bye() -> ByeResponse:
        """Say that this client is leaving.

        A hint to a daemon started with --idle-exit: it shortens the idle wait only while nothing else happens.
        Running work, a stream, or another request keeps the daemon running. Other daemon modes ignore it.
        """

    @contract.route("GET", "/mcp/connections", core=False, responses={
        503: {"model": ErrorResponse, "description": "Local MCP connection management is unavailable."},
    })
    def list_mcp_connections() -> McpConnectionList:
        """List active, read-only MCP connections on this device without their secrets."""

    @contract.route("POST", "/mcp/connections", core=False, status=201, responses={
        503: {"model": ErrorResponse, "description": "Local MCP connection management is unavailable."},
        404: {"model": ErrorResponse, "description": "The project was not found."},
    })
    def create_mcp_connection(request: Annotated[NewMcpConnection, Body()]) -> IssuedMcpConnection:
        """Grant read access to one project and return a new secret once.

        Requires the local daemon credential and the default read-only MCP endpoint. The external
        client can share the data it reads. Creating a connection never invokes a provider.
        """

    @contract.route("DELETE", "/mcp/connections/{connection_id}", core=False, responses={
        503: {"model": ErrorResponse, "description": "Local MCP connection management is unavailable."},
    })
    def revoke_mcp_connection(connection_id: Annotated[str, Path(min_length=1)]) -> McpConnectionList:
        """Revoke a connection for subsequent calls and return the active list. Safe to repeat."""
