from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.card_response import CardResponse
from ...models.card_update import CardUpdate
from ...models.error_response import ErrorResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    card_id: str,
    *,
    body: CardUpdate | Unset = UNSET,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "patch",
        "url": "/projects/{project_id}/cards/{card_id}".format(
            project_id=quote(str(project_id), safe=""),
            card_id=quote(str(card_id), safe=""),
        ),
    }

    if not isinstance(body, Unset):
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
    body: CardUpdate | Unset = UNSET,
) -> Response[CardResponse | ErrorResponse]:
    """Change a card.

     Each field left out keeps its value, and an update that leaves every field out changes nothing. The
    title and
    content are written first, then the parent and place, each as its own change in the project's
    history. A card
    in the trash or in another project is not found, and neither is a new parent that does not exist or
    is in the
    trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain
    card, is
    an InvalidMove.

    A new title or content needs base_revision, the revision it was written from. When the card has
    changed since,
    both changes are merged as Git merges a file, so the card returned may hold more than was sent.
    Changes to
    the same lines or lines next to each other, two different new titles, and a revision Holder can't
    find are a
    Conflict, and nothing is saved: read the card again and redo the change.

    Args:
        project_id (str):
        card_id (str):
        body (CardUpdate | Unset): Changes to a card. Each field left out keeps its value.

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
    body: CardUpdate | Unset = UNSET,
) -> CardResponse | ErrorResponse | None:
    """Change a card.

     Each field left out keeps its value, and an update that leaves every field out changes nothing. The
    title and
    content are written first, then the parent and place, each as its own change in the project's
    history. A card
    in the trash or in another project is not found, and neither is a new parent that does not exist or
    is in the
    trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain
    card, is
    an InvalidMove.

    A new title or content needs base_revision, the revision it was written from. When the card has
    changed since,
    both changes are merged as Git merges a file, so the card returned may hold more than was sent.
    Changes to
    the same lines or lines next to each other, two different new titles, and a revision Holder can't
    find are a
    Conflict, and nothing is saved: read the card again and redo the change.

    Args:
        project_id (str):
        card_id (str):
        body (CardUpdate | Unset): Changes to a card. Each field left out keeps its value.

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
    body: CardUpdate | Unset = UNSET,
) -> Response[CardResponse | ErrorResponse]:
    """Change a card.

     Each field left out keeps its value, and an update that leaves every field out changes nothing. The
    title and
    content are written first, then the parent and place, each as its own change in the project's
    history. A card
    in the trash or in another project is not found, and neither is a new parent that does not exist or
    is in the
    trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain
    card, is
    an InvalidMove.

    A new title or content needs base_revision, the revision it was written from. When the card has
    changed since,
    both changes are merged as Git merges a file, so the card returned may hold more than was sent.
    Changes to
    the same lines or lines next to each other, two different new titles, and a revision Holder can't
    find are a
    Conflict, and nothing is saved: read the card again and redo the change.

    Args:
        project_id (str):
        card_id (str):
        body (CardUpdate | Unset): Changes to a card. Each field left out keeps its value.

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
    body: CardUpdate | Unset = UNSET,
) -> CardResponse | ErrorResponse | None:
    """Change a card.

     Each field left out keeps its value, and an update that leaves every field out changes nothing. The
    title and
    content are written first, then the parent and place, each as its own change in the project's
    history. A card
    in the trash or in another project is not found, and neither is a new parent that does not exist or
    is in the
    trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain
    card, is
    an InvalidMove.

    A new title or content needs base_revision, the revision it was written from. When the card has
    changed since,
    both changes are merged as Git merges a file, so the card returned may hold more than was sent.
    Changes to
    the same lines or lines next to each other, two different new titles, and a revision Holder can't
    find are a
    Conflict, and nothing is saved: read the card again and redo the change.

    Args:
        project_id (str):
        card_id (str):
        body (CardUpdate | Unset): Changes to a card. Each field left out keeps its value.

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
