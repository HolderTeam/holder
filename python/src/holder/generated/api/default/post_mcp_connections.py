from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.issued_mcp_connection_response import IssuedMcpConnectionResponse
from ...models.new_mcp_connection import NewMcpConnection
from ...types import Response


def _get_kwargs(
    *,
    body: NewMcpConnection,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/mcp/connections",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | IssuedMcpConnectionResponse | None:
    if response.status_code == 201:
        response_201 = IssuedMcpConnectionResponse.from_dict(response.json())

        return response_201

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 404:
        response_404 = ErrorResponse.from_dict(response.json())

        return response_404

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if response.status_code == 503:
        response_503 = ErrorResponse.from_dict(response.json())

        return response_503

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | IssuedMcpConnectionResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: NewMcpConnection,
) -> Response[ErrorResponse | IssuedMcpConnectionResponse]:
    """Grant read access to one project and return a new secret once.

     Requires the local daemon credential and the default read-only MCP endpoint. The external
    client can share the data it reads. Creating a connection never invokes a provider.

    Args:
        body (NewMcpConnection): A named read-only connection to exactly one local project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IssuedMcpConnectionResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    *,
    client: AuthenticatedClient | Client,
    body: NewMcpConnection,
) -> ErrorResponse | IssuedMcpConnectionResponse | None:
    """Grant read access to one project and return a new secret once.

     Requires the local daemon credential and the default read-only MCP endpoint. The external
    client can share the data it reads. Creating a connection never invokes a provider.

    Args:
        body (NewMcpConnection): A named read-only connection to exactly one local project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IssuedMcpConnectionResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: NewMcpConnection,
) -> Response[ErrorResponse | IssuedMcpConnectionResponse]:
    """Grant read access to one project and return a new secret once.

     Requires the local daemon credential and the default read-only MCP endpoint. The external
    client can share the data it reads. Creating a connection never invokes a provider.

    Args:
        body (NewMcpConnection): A named read-only connection to exactly one local project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IssuedMcpConnectionResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: NewMcpConnection,
) -> ErrorResponse | IssuedMcpConnectionResponse | None:
    """Grant read access to one project and return a new secret once.

     Requires the local daemon credential and the default read-only MCP endpoint. The external
    client can share the data it reads. Creating a connection never invokes a provider.

    Args:
        body (NewMcpConnection): A named read-only connection to exactly one local project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IssuedMcpConnectionResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
