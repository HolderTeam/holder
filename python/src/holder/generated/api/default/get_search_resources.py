from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.search_resource_list_response import SearchResourceListResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    *,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    offset: int | Unset = 0,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["project_id"] = project_id

    params["q"] = q

    params["limit"] = limit

    params["offset"] = offset

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/search/resources",
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | SearchResourceListResponse | None:
    if response.status_code == 200:
        response_200 = SearchResourceListResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | SearchResourceListResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    offset: int | Unset = 0,
) -> Response[ErrorResponse | SearchResourceListResponse]:
    """Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

     Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

    Args:
        project_id (str):
        q (str): An SQLite FTS5 query for resource labels, types, metadata and saved PDF text.
        limit (int | Unset):  Default: 20.
        offset (int | Unset):  Default: 0.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SearchResourceListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        q=q,
        limit=limit,
        offset=offset,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    offset: int | Unset = 0,
) -> ErrorResponse | SearchResourceListResponse | None:
    """Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

     Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

    Args:
        project_id (str):
        q (str): An SQLite FTS5 query for resource labels, types, metadata and saved PDF text.
        limit (int | Unset):  Default: 20.
        offset (int | Unset):  Default: 0.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SearchResourceListResponse
    """

    return sync_detailed(
        client=client,
        project_id=project_id,
        q=q,
        limit=limit,
        offset=offset,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    offset: int | Unset = 0,
) -> Response[ErrorResponse | SearchResourceListResponse]:
    """Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

     Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

    Args:
        project_id (str):
        q (str): An SQLite FTS5 query for resource labels, types, metadata and saved PDF text.
        limit (int | Unset):  Default: 20.
        offset (int | Unset):  Default: 0.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SearchResourceListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        q=q,
        limit=limit,
        offset=offset,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    offset: int | Unset = 0,
) -> ErrorResponse | SearchResourceListResponse | None:
    """Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

     Search a project's resource metadata and saved PDF pages, ordered by relevance, best first.

    Args:
        project_id (str):
        q (str): An SQLite FTS5 query for resource labels, types, metadata and saved PDF text.
        limit (int | Unset):  Default: 20.
        offset (int | Unset):  Default: 0.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SearchResourceListResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            project_id=project_id,
            q=q,
            limit=limit,
            offset=offset,
        )
    ).parsed
