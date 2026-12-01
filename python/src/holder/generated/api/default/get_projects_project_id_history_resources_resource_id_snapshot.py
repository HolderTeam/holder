from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.resource_history_snapshot_response import ResourceHistorySnapshotResponse
from ...types import UNSET, Response


def _get_kwargs(
    project_id: str,
    resource_id: str,
    *,
    oid: str,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["oid"] = oid

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/history/resources/{resource_id}/snapshot".format(
            project_id=quote(str(project_id), safe=""),
            resource_id=quote(str(resource_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ResourceHistorySnapshotResponse | None:
    if response.status_code == 200:
        response_200 = ResourceHistorySnapshotResponse.from_dict(response.json())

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

    if response.status_code == 413:
        response_413 = ErrorResponse.from_dict(response.json())

        return response_413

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
) -> Response[ErrorResponse | ResourceHistorySnapshotResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    oid: str,
) -> Response[ErrorResponse | ResourceHistorySnapshotResponse]:
    """Read a resource snapshot at a selected revision, including an explicit absent state.

     Read a resource snapshot at a selected revision, including an explicit absent state.

    Args:
        project_id (str):
        resource_id (str):
        oid (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ResourceHistorySnapshotResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        oid=oid,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    oid: str,
) -> ErrorResponse | ResourceHistorySnapshotResponse | None:
    """Read a resource snapshot at a selected revision, including an explicit absent state.

     Read a resource snapshot at a selected revision, including an explicit absent state.

    Args:
        project_id (str):
        resource_id (str):
        oid (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ResourceHistorySnapshotResponse
    """

    return sync_detailed(
        project_id=project_id,
        resource_id=resource_id,
        client=client,
        oid=oid,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    oid: str,
) -> Response[ErrorResponse | ResourceHistorySnapshotResponse]:
    """Read a resource snapshot at a selected revision, including an explicit absent state.

     Read a resource snapshot at a selected revision, including an explicit absent state.

    Args:
        project_id (str):
        resource_id (str):
        oid (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ResourceHistorySnapshotResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        oid=oid,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    oid: str,
) -> ErrorResponse | ResourceHistorySnapshotResponse | None:
    """Read a resource snapshot at a selected revision, including an explicit absent state.

     Read a resource snapshot at a selected revision, including an explicit absent state.

    Args:
        project_id (str):
        resource_id (str):
        oid (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ResourceHistorySnapshotResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            resource_id=resource_id,
            client=client,
            oid=oid,
        )
    ).parsed
