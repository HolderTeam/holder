from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.missing_project_response import MissingProjectResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
) -> dict[str, Any]:

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/missing-projects/{project_id}/remove".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | MissingProjectResponse | None:
    if response.status_code == 200:
        response_200 = MissingProjectResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 404:
        response_404 = ErrorResponse.from_dict(response.json())

        return response_404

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
) -> Response[ErrorResponse | MissingProjectResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ErrorResponse | MissingProjectResponse]:
    """Remove a project from Home's list, on all of the person's devices.

     For a project they are finished with, that isn't on this device. No device lists it or opens it by
    itself any
    more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's
    key, so
    open_missing_project can still bring it back.

    A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't
    be read, is
    a Conflict. Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MissingProjectResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ErrorResponse | MissingProjectResponse | None:
    """Remove a project from Home's list, on all of the person's devices.

     For a project they are finished with, that isn't on this device. No device lists it or opens it by
    itself any
    more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's
    key, so
    open_missing_project can still bring it back.

    A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't
    be read, is
    a Conflict. Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MissingProjectResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ErrorResponse | MissingProjectResponse]:
    """Remove a project from Home's list, on all of the person's devices.

     For a project they are finished with, that isn't on this device. No device lists it or opens it by
    itself any
    more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's
    key, so
    open_missing_project can still bring it back.

    A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't
    be read, is
    a Conflict. Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MissingProjectResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ErrorResponse | MissingProjectResponse | None:
    """Remove a project from Home's list, on all of the person's devices.

     For a project they are finished with, that isn't on this device. No device lists it or opens it by
    itself any
    more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's
    key, so
    open_missing_project can still bring it back.

    A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't
    be read, is
    a Conflict. Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MissingProjectResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
        )
    ).parsed
