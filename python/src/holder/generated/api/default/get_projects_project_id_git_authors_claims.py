from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.claim_page_response import ClaimPageResponse
from ...models.error_response import ErrorResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    *,
    identity_id: None | str | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    json_identity_id: None | str | Unset
    if isinstance(identity_id, Unset):
        json_identity_id = UNSET
    else:
        json_identity_id = identity_id
    params["identity_id"] = json_identity_id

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
        "url": "/projects/{project_id}/git-authors/claims".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ClaimPageResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = ClaimPageResponse.from_dict(response.json())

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
) -> Response[ClaimPageResponse | ErrorResponse]:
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
    identity_id: None | str | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> Response[ClaimPageResponse | ErrorResponse]:
    """Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

     Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

    Args:
        project_id (str):
        identity_id (None | str | Unset): Only this person's associations.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue the same listing.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClaimPageResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        limit=limit,
        cursor=cursor,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    identity_id: None | str | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> ClaimPageResponse | ErrorResponse | None:
    """Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

     Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

    Args:
        project_id (str):
        identity_id (None | str | Unset): Only this person's associations.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue the same listing.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClaimPageResponse | ErrorResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        identity_id=identity_id,
        limit=limit,
        cursor=cursor,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    identity_id: None | str | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> Response[ClaimPageResponse | ErrorResponse]:
    """Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

     Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

    Args:
        project_id (str):
        identity_id (None | str | Unset): Only this person's associations.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue the same listing.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClaimPageResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        limit=limit,
        cursor=cursor,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    identity_id: None | str | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> ClaimPageResponse | ErrorResponse | None:
    """Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

     Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.

    Args:
        project_id (str):
        identity_id (None | str | Unset): Only this person's associations.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue the same listing.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClaimPageResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            identity_id=identity_id,
            limit=limit,
            cursor=cursor,
        )
    ).parsed
