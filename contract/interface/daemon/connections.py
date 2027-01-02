"""Device-local MCP connections. The credential is returned only when issued."""

from typing import Annotated, Literal

from authoring import Field, Int64, Record


class NewMcpConnection(Record):
    """A named read-only connection to exactly one local project."""

    name: Annotated[str, Field(min_length=1, max_length=64)]
    """A label chosen by the person granting access."""
    project_id: Annotated[str, Field(min_length=1)]
    """The exact project ID, independent of the project's display name."""
    expires_in_seconds: Int64 | None
    """Seconds of access, from 1 to 31536000. Explicit null allows access until revoked."""


class McpConnection(Record):
    """Details a person can inspect without seeing the secret again."""

    connection_id: str
    """Stable ID to use for revocation, even if two clients have the same name."""
    name: str
    """Label supplied when granting access."""
    project_id: str
    """The only project this client can read."""
    access: Literal["read_only"]
    """The operations available to this client."""
    created_at: Int64
    """Unix seconds."""
    expires_at: Int64 | None
    """Unix seconds. Null means until revoked."""


class IssuedMcpConnection(Record):
    """Keep the token private. Only the named client needs it."""

    connection: McpConnection
    """The new connection, as it will appear in the list."""
    token: str
    """Bearer credential for the local MCP endpoint only."""


class McpConnectionList(Record):
    """Active connections on this computer, oldest first."""

    connections: list[McpConnection]
    """Connections that have not expired or been revoked."""
