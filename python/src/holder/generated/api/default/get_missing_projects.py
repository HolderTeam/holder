from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.missing_project_list_response import MissingProjectListResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    *,
    removed: bool | Unset = False,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["removed"] = removed

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/missing-projects",
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | MissingProjectListResponse | None:
    if response.status_code == 200:
        response_200 = MissingProjectListResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 409:
        response_409 = ErrorResponse.from_dict(response.json())

        return response_409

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
) -> Response[ErrorResponse | MissingProjectListResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    removed: bool | Unset = False,
) -> Response[ErrorResponse | MissingProjectListResponse]:
    """List the person's projects whose cards aren't on this device, by name, and why.

     Home lists every project its person has. A device that has a Home opens the ones that have synced by
    itself, so
    what is left here needs someone to know about it. On a device without a Home, only projects waiting
    for their
    first sync are listed.

    Args:
        removed (bool | Unset): List the projects the person removed from their list instead.
            Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MissingProjectListResponse]
    """

    kwargs = _get_kwargs(
        removed=removed,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    *,
    client: AuthenticatedClient | Client,
    removed: bool | Unset = False,
) -> ErrorResponse | MissingProjectListResponse | None:
    """List the person's projects whose cards aren't on this device, by name, and why.

     Home lists every project its person has. A device that has a Home opens the ones that have synced by
    itself, so
    what is left here needs someone to know about it. On a device without a Home, only projects waiting
    for their
    first sync are listed.

    Args:
        removed (bool | Unset): List the projects the person removed from their list instead.
            Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MissingProjectListResponse
    """

    return sync_detailed(
        client=client,
        removed=removed,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    removed: bool | Unset = False,
) -> Response[ErrorResponse | MissingProjectListResponse]:
    """List the person's projects whose cards aren't on this device, by name, and why.

     Home lists every project its person has. A device that has a Home opens the ones that have synced by
    itself, so
    what is left here needs someone to know about it. On a device without a Home, only projects waiting
    for their
    first sync are listed.

    Args:
        removed (bool | Unset): List the projects the person removed from their list instead.
            Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MissingProjectListResponse]
    """

    kwargs = _get_kwargs(
        removed=removed,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    removed: bool | Unset = False,
) -> ErrorResponse | MissingProjectListResponse | None:
    """List the person's projects whose cards aren't on this device, by name, and why.

     Home lists every project its person has. A device that has a Home opens the ones that have synced by
    itself, so
    what is left here needs someone to know about it. On a device without a Home, only projects waiting
    for their
    first sync are listed.

    Args:
        removed (bool | Unset): List the projects the person removed from their list instead.
            Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MissingProjectListResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            removed=removed,
        )
    ).parsed
