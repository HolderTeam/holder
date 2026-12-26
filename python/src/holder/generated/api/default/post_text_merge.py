from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.merge_text_request import MergeTextRequest
from ...models.merged_text_response import MergedTextResponse
from ...types import Response


def _get_kwargs(
    *,
    body: MergeTextRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/text/merge",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | MergedTextResponse | None:
    if response.status_code == 200:
        response_200 = MergedTextResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | MergedTextResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: MergeTextRequest,
) -> Response[ErrorResponse | MergedTextResponse]:
    """Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.

     For an editor whose text changed while a save was under way: base is the text it sent, mine the text
    it
    holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.

    Args:
        body (MergeTextRequest): Two edits of one text, and the text both started from.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MergedTextResponse]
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
    body: MergeTextRequest,
) -> ErrorResponse | MergedTextResponse | None:
    """Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.

     For an editor whose text changed while a save was under way: base is the text it sent, mine the text
    it
    holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.

    Args:
        body (MergeTextRequest): Two edits of one text, and the text both started from.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MergedTextResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: MergeTextRequest,
) -> Response[ErrorResponse | MergedTextResponse]:
    """Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.

     For an editor whose text changed while a save was under way: base is the text it sent, mine the text
    it
    holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.

    Args:
        body (MergeTextRequest): Two edits of one text, and the text both started from.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MergedTextResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: MergeTextRequest,
) -> ErrorResponse | MergedTextResponse | None:
    """Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.

     For an editor whose text changed while a save was under way: base is the text it sent, mine the text
    it
    holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.

    Args:
        body (MergeTextRequest): Two edits of one text, and the text both started from.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MergedTextResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
