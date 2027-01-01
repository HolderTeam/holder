from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.card_move import CardMove
from ...models.card_response import CardResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    card_id: str,
    *,
    body: CardMove,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/cards/{card_id}/move".format(
            project_id=quote(str(project_id), safe=""),
            card_id=quote(str(card_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> CardResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = CardResponse.from_dict(response.json())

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

    if response.status_code == 422:
        response_422 = ErrorResponse.from_dict(response.json())

        return response_422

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
) -> Response[CardResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    card_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: CardMove,
) -> Response[CardResponse | ErrorResponse]:
    """Move a card in its project's hierarchy.

     When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in
    the same
    change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A
    card in the
    trash or in another project is not found, and neither is a target or parent that does not exist or
    is in the
    trash. A plain card can't go in a conversation or under an AI card, which the main views don't show:
    that is an
    InvalidMove. A move that changes nothing writes nothing.

    Args:
        project_id (str):
        card_id (str):
        body (CardMove): Where to move a card, relative to another card or among its siblings.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        card_id=card_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    card_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: CardMove,
) -> CardResponse | ErrorResponse | None:
    """Move a card in its project's hierarchy.

     When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in
    the same
    change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A
    card in the
    trash or in another project is not found, and neither is a target or parent that does not exist or
    is in the
    trash. A plain card can't go in a conversation or under an AI card, which the main views don't show:
    that is an
    InvalidMove. A move that changes nothing writes nothing.

    Args:
        project_id (str):
        card_id (str):
        body (CardMove): Where to move a card, relative to another card or among its siblings.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardResponse | ErrorResponse
    """

    return sync_detailed(
        project_id=project_id,
        card_id=card_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    card_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: CardMove,
) -> Response[CardResponse | ErrorResponse]:
    """Move a card in its project's hierarchy.

     When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in
    the same
    change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A
    card in the
    trash or in another project is not found, and neither is a target or parent that does not exist or
    is in the
    trash. A plain card can't go in a conversation or under an AI card, which the main views don't show:
    that is an
    InvalidMove. A move that changes nothing writes nothing.

    Args:
        project_id (str):
        card_id (str):
        body (CardMove): Where to move a card, relative to another card or among its siblings.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        card_id=card_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    card_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: CardMove,
) -> CardResponse | ErrorResponse | None:
    """Move a card in its project's hierarchy.

     When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in
    the same
    change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A
    card in the
    trash or in another project is not found, and neither is a target or parent that does not exist or
    is in the
    trash. A plain card can't go in a conversation or under an AI card, which the main views don't show:
    that is an
    InvalidMove. A move that changes nothing writes nothing.

    Args:
        project_id (str):
        card_id (str):
        body (CardMove): Where to move a card, relative to another card or among its siblings.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            card_id=card_id,
            client=client,
            body=body,
        )
    ).parsed
