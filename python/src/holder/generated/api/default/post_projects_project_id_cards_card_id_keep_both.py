from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.card_version_to_keep import CardVersionToKeep
from ...models.error_response import ErrorResponse
from ...models.kept_card_versions_response import KeptCardVersionsResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    card_id: str,
    *,
    body: CardVersionToKeep,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/cards/{card_id}/keep-both".format(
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
) -> ErrorResponse | KeptCardVersionsResponse | None:
    if response.status_code == 200:
        response_200 = KeptCardVersionsResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | KeptCardVersionsResponse]:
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
    body: CardVersionToKeep,
) -> Response[ErrorResponse | KeptCardVersionsResponse]:
    """Save a card's new text and keep the version it replaces as a separate card.

     For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict,
    and this
    saves it without losing the other version. The version replaced becomes a new card, the last of the
    card's
    siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones.
    It is a
    conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on
    it.

    Both cards are written as one change in the project's history. When the card is no longer at
    replaced_revision
    nothing is written and the error is Conflict: get the card again to see which version would now be
    replaced.

    Args:
        project_id (str):
        card_id (str):
        body (CardVersionToKeep): New text for a card, and the version of the card it replaces.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | KeptCardVersionsResponse]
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
    body: CardVersionToKeep,
) -> ErrorResponse | KeptCardVersionsResponse | None:
    """Save a card's new text and keep the version it replaces as a separate card.

     For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict,
    and this
    saves it without losing the other version. The version replaced becomes a new card, the last of the
    card's
    siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones.
    It is a
    conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on
    it.

    Both cards are written as one change in the project's history. When the card is no longer at
    replaced_revision
    nothing is written and the error is Conflict: get the card again to see which version would now be
    replaced.

    Args:
        project_id (str):
        card_id (str):
        body (CardVersionToKeep): New text for a card, and the version of the card it replaces.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | KeptCardVersionsResponse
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
    body: CardVersionToKeep,
) -> Response[ErrorResponse | KeptCardVersionsResponse]:
    """Save a card's new text and keep the version it replaces as a separate card.

     For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict,
    and this
    saves it without losing the other version. The version replaced becomes a new card, the last of the
    card's
    siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones.
    It is a
    conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on
    it.

    Both cards are written as one change in the project's history. When the card is no longer at
    replaced_revision
    nothing is written and the error is Conflict: get the card again to see which version would now be
    replaced.

    Args:
        project_id (str):
        card_id (str):
        body (CardVersionToKeep): New text for a card, and the version of the card it replaces.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | KeptCardVersionsResponse]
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
    body: CardVersionToKeep,
) -> ErrorResponse | KeptCardVersionsResponse | None:
    """Save a card's new text and keep the version it replaces as a separate card.

     For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict,
    and this
    saves it without losing the other version. The version replaced becomes a new card, the last of the
    card's
    siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones.
    It is a
    conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on
    it.

    Both cards are written as one change in the project's history. When the card is no longer at
    replaced_revision
    nothing is written and the error is Conflict: get the card again to see which version would now be
    replaced.

    Args:
        project_id (str):
        card_id (str):
        body (CardVersionToKeep): New text for a card, and the version of the card it replaces.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | KeptCardVersionsResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            card_id=card_id,
            client=client,
            body=body,
        )
    ).parsed
