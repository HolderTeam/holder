from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.resource_history_page_response import ResourceHistoryPageResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    resource_id: str,
    *,
    limit: int | Unset = 50,
    cursor: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["limit"] = limit

    json_cursor: None | str | Unset
    if isinstance(cursor, Unset):
        json_cursor = UNSET
    else:
        json_cursor = cursor
    params["cursor"] = json_cursor

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/history/resources/{resource_id}".format(
            project_id=quote(str(project_id), safe=""),
            resource_id=quote(str(resource_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ResourceHistoryPageResponse | None:
    if response.status_code == 200:
        response_200 = ResourceHistoryPageResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | ResourceHistoryPageResponse]:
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
    limit: int | Unset = 50,
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | ResourceHistoryPageResponse]:
    """List saved metadata revisions for a resource.

     Returns commits reachable from project HEAD whose first-parent change created or removed the
    resource
    or changed its type, label or metadata, as well as explicit metadata restores. Asset and placement
    changes
    alone do not make a metadata revision.
    The resource need not be present at HEAD. A page can be empty with a continuation cursor.

    Args:
        project_id (str):
        resource_id (str):
        limit (int | Unset):  Default: 50.
        cursor (None | str | Unset): A full commit ID from next_cursor.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ResourceHistoryPageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        limit=limit,
        cursor=cursor,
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
    limit: int | Unset = 50,
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | ResourceHistoryPageResponse | None:
    """List saved metadata revisions for a resource.

     Returns commits reachable from project HEAD whose first-parent change created or removed the
    resource
    or changed its type, label or metadata, as well as explicit metadata restores. Asset and placement
    changes
    alone do not make a metadata revision.
    The resource need not be present at HEAD. A page can be empty with a continuation cursor.

    Args:
        project_id (str):
        resource_id (str):
        limit (int | Unset):  Default: 50.
        cursor (None | str | Unset): A full commit ID from next_cursor.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ResourceHistoryPageResponse
    """

    return sync_detailed(
        project_id=project_id,
        resource_id=resource_id,
        client=client,
        limit=limit,
        cursor=cursor,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    limit: int | Unset = 50,
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | ResourceHistoryPageResponse]:
    """List saved metadata revisions for a resource.

     Returns commits reachable from project HEAD whose first-parent change created or removed the
    resource
    or changed its type, label or metadata, as well as explicit metadata restores. Asset and placement
    changes
    alone do not make a metadata revision.
    The resource need not be present at HEAD. A page can be empty with a continuation cursor.

    Args:
        project_id (str):
        resource_id (str):
        limit (int | Unset):  Default: 50.
        cursor (None | str | Unset): A full commit ID from next_cursor.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ResourceHistoryPageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        limit=limit,
        cursor=cursor,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    resource_id: str,
    *,
    client: AuthenticatedClient | Client,
    limit: int | Unset = 50,
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | ResourceHistoryPageResponse | None:
    """List saved metadata revisions for a resource.

     Returns commits reachable from project HEAD whose first-parent change created or removed the
    resource
    or changed its type, label or metadata, as well as explicit metadata restores. Asset and placement
    changes
    alone do not make a metadata revision.
    The resource need not be present at HEAD. A page can be empty with a continuation cursor.

    Args:
        project_id (str):
        resource_id (str):
        limit (int | Unset):  Default: 50.
        cursor (None | str | Unset): A full commit ID from next_cursor.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ResourceHistoryPageResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            resource_id=resource_id,
            client=client,
            limit=limit,
            cursor=cursor,
        )
    ).parsed
