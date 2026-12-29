from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.identity_search_hit_page_response import IdentitySearchHitPageResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    *,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    cursor: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["project_id"] = project_id

    params["q"] = q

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
        "url": "/search/identities",
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | IdentitySearchHitPageResponse | None:
    if response.status_code == 200:
        response_200 = IdentitySearchHitPageResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | IdentitySearchHitPageResponse]:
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
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | IdentitySearchHitPageResponse]:
    """Find people by name, alias or the subject of a linked card.

     Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
    the start of a name, then prefixes starting at later words. Repeat that order for spelling
    variants ignoring Latin accents and matching straight and curly apostrophes.

    Search titles, bodies and tags for the phrase. If no live card linked to a person in
    this project matches it, try all the words in any order on one card. Quotes and words
    like OR never act as operators. People found only through cards follow by best card
    relevance. Ties use identity ID. A mention does not establish expertise.

    Args:
        project_id (str):
        q (str): The start of any word in a name or alias, or words remembered from a linked card.
        limit (int | Unset):  Default: 20.
        cursor (None | str | Unset): Continue the same project and query.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentitySearchHitPageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        q=q,
        limit=limit,
        cursor=cursor,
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
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | IdentitySearchHitPageResponse | None:
    """Find people by name, alias or the subject of a linked card.

     Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
    the start of a name, then prefixes starting at later words. Repeat that order for spelling
    variants ignoring Latin accents and matching straight and curly apostrophes.

    Search titles, bodies and tags for the phrase. If no live card linked to a person in
    this project matches it, try all the words in any order on one card. Quotes and words
    like OR never act as operators. People found only through cards follow by best card
    relevance. Ties use identity ID. A mention does not establish expertise.

    Args:
        project_id (str):
        q (str): The start of any word in a name or alias, or words remembered from a linked card.
        limit (int | Unset):  Default: 20.
        cursor (None | str | Unset): Continue the same project and query.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentitySearchHitPageResponse
    """

    return sync_detailed(
        client=client,
        project_id=project_id,
        q=q,
        limit=limit,
        cursor=cursor,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | IdentitySearchHitPageResponse]:
    """Find people by name, alias or the subject of a linked card.

     Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
    the start of a name, then prefixes starting at later words. Repeat that order for spelling
    variants ignoring Latin accents and matching straight and curly apostrophes.

    Search titles, bodies and tags for the phrase. If no live card linked to a person in
    this project matches it, try all the words in any order on one card. Quotes and words
    like OR never act as operators. People found only through cards follow by best card
    relevance. Ties use identity ID. A mention does not establish expertise.

    Args:
        project_id (str):
        q (str): The start of any word in a name or alias, or words remembered from a linked card.
        limit (int | Unset):  Default: 20.
        cursor (None | str | Unset): Continue the same project and query.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentitySearchHitPageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        q=q,
        limit=limit,
        cursor=cursor,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    q: str,
    limit: int | Unset = 20,
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | IdentitySearchHitPageResponse | None:
    """Find people by name, alias or the subject of a linked card.

     Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
    the start of a name, then prefixes starting at later words. Repeat that order for spelling
    variants ignoring Latin accents and matching straight and curly apostrophes.

    Search titles, bodies and tags for the phrase. If no live card linked to a person in
    this project matches it, try all the words in any order on one card. Quotes and words
    like OR never act as operators. People found only through cards follow by best card
    relevance. Ties use identity ID. A mention does not establish expertise.

    Args:
        project_id (str):
        q (str): The start of any word in a name or alias, or words remembered from a linked card.
        limit (int | Unset):  Default: 20.
        cursor (None | str | Unset): Continue the same project and query.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentitySearchHitPageResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            project_id=project_id,
            q=q,
            limit=limit,
            cursor=cursor,
        )
    ).parsed
