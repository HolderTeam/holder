from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.card_connections_request import CardConnectionsRequest
from ...models.card_connections_response import CardConnectionsResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    *,
    body: CardConnectionsRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/search/card-connections",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> CardConnectionsResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = CardConnectionsResponse.from_dict(response.json())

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

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[CardConnectionsResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: CardConnectionsRequest,
) -> Response[CardConnectionsResponse | ErrorResponse]:
    """Suggest tags and links for a card from its project's own tags and card titles.

     Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
    scheme, run as a project tag's words or another live card's title does, next to each
    other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last
    part, split at - and _; a title has
    at most eight words. Words within the card's own tags are left out, as are tags it
    carries, itself, and cards it already links to. A title of one word matches only as
    written, ignoring case. Exact matches come first, then those whose words are rarer across
    the project, by term statistics, and that occur more often and earlier, the title
    counting three times.

    Tags that similar cards carry are suggested too, whether or not the card mentions them.
    Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
    must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
    counted. A missing or trashed card is not found.

    Args:
        body (CardConnectionsRequest): A card to suggest tags and links for, from its project's
            own vocabulary.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardConnectionsResponse | ErrorResponse]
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
    body: CardConnectionsRequest,
) -> CardConnectionsResponse | ErrorResponse | None:
    """Suggest tags and links for a card from its project's own tags and card titles.

     Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
    scheme, run as a project tag's words or another live card's title does, next to each
    other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last
    part, split at - and _; a title has
    at most eight words. Words within the card's own tags are left out, as are tags it
    carries, itself, and cards it already links to. A title of one word matches only as
    written, ignoring case. Exact matches come first, then those whose words are rarer across
    the project, by term statistics, and that occur more often and earlier, the title
    counting three times.

    Tags that similar cards carry are suggested too, whether or not the card mentions them.
    Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
    must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
    counted. A missing or trashed card is not found.

    Args:
        body (CardConnectionsRequest): A card to suggest tags and links for, from its project's
            own vocabulary.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardConnectionsResponse | ErrorResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: CardConnectionsRequest,
) -> Response[CardConnectionsResponse | ErrorResponse]:
    """Suggest tags and links for a card from its project's own tags and card titles.

     Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
    scheme, run as a project tag's words or another live card's title does, next to each
    other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last
    part, split at - and _; a title has
    at most eight words. Words within the card's own tags are left out, as are tags it
    carries, itself, and cards it already links to. A title of one word matches only as
    written, ignoring case. Exact matches come first, then those whose words are rarer across
    the project, by term statistics, and that occur more often and earlier, the title
    counting three times.

    Tags that similar cards carry are suggested too, whether or not the card mentions them.
    Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
    must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
    counted. A missing or trashed card is not found.

    Args:
        body (CardConnectionsRequest): A card to suggest tags and links for, from its project's
            own vocabulary.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardConnectionsResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: CardConnectionsRequest,
) -> CardConnectionsResponse | ErrorResponse | None:
    """Suggest tags and links for a card from its project's own tags and card titles.

     Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
    scheme, run as a project tag's words or another live card's title does, next to each
    other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last
    part, split at - and _; a title has
    at most eight words. Words within the card's own tags are left out, as are tags it
    carries, itself, and cards it already links to. A title of one word matches only as
    written, ignoring case. Exact matches come first, then those whose words are rarer across
    the project, by term statistics, and that occur more often and earlier, the title
    counting three times.

    Tags that similar cards carry are suggested too, whether or not the card mentions them.
    Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
    must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
    counted. A missing or trashed card is not found.

    Args:
        body (CardConnectionsRequest): A card to suggest tags and links for, from its project's
            own vocabulary.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardConnectionsResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
