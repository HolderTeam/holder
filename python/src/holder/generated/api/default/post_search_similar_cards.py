from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.similar_cards_request import SimilarCardsRequest
from ...models.similar_cards_response import SimilarCardsResponse
from ...types import Response


def _get_kwargs(
    *,
    body: SimilarCardsRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/search/similar-cards",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | SimilarCardsResponse | None:
    if response.status_code == 200:
        response_200 = SimilarCardsResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | SimilarCardsResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: SimilarCardsRequest,
) -> Response[ErrorResponse | SimilarCardsResponse]:
    """Find cards similar to a card among its project's cards.

     Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
    them, words rarer in the project weighing more. Tags listed in a card's front matter don't
    count. Every card returned shares a telling word with this one, but they are not promised
    to be the most similar in the project: in a large one, a closer card may be missed. How
    cards are found may change between versions. AI cards and threads are not returned, as in the
    main lists, but this card may be one. A missing or trashed card is not found.

    Args:
        body (SimilarCardsRequest): A card to find similar cards to, within its project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SimilarCardsResponse]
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
    body: SimilarCardsRequest,
) -> ErrorResponse | SimilarCardsResponse | None:
    """Find cards similar to a card among its project's cards.

     Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
    them, words rarer in the project weighing more. Tags listed in a card's front matter don't
    count. Every card returned shares a telling word with this one, but they are not promised
    to be the most similar in the project: in a large one, a closer card may be missed. How
    cards are found may change between versions. AI cards and threads are not returned, as in the
    main lists, but this card may be one. A missing or trashed card is not found.

    Args:
        body (SimilarCardsRequest): A card to find similar cards to, within its project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SimilarCardsResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: SimilarCardsRequest,
) -> Response[ErrorResponse | SimilarCardsResponse]:
    """Find cards similar to a card among its project's cards.

     Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
    them, words rarer in the project weighing more. Tags listed in a card's front matter don't
    count. Every card returned shares a telling word with this one, but they are not promised
    to be the most similar in the project: in a large one, a closer card may be missed. How
    cards are found may change between versions. AI cards and threads are not returned, as in the
    main lists, but this card may be one. A missing or trashed card is not found.

    Args:
        body (SimilarCardsRequest): A card to find similar cards to, within its project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SimilarCardsResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: SimilarCardsRequest,
) -> ErrorResponse | SimilarCardsResponse | None:
    """Find cards similar to a card among its project's cards.

     Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
    them, words rarer in the project weighing more. Tags listed in a card's front matter don't
    count. Every card returned shares a telling word with this one, but they are not promised
    to be the most similar in the project: in a large one, a closer card may be missed. How
    cards are found may change between versions. AI cards and threads are not returned, as in the
    main lists, but this card may be one. A missing or trashed card is not found.

    Args:
        body (SimilarCardsRequest): A card to find similar cards to, within its project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SimilarCardsResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
