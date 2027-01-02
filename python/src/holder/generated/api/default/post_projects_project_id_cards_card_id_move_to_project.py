from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.card_move_to_project import CardMoveToProject
from ...models.cards_moved_response import CardsMovedResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    card_id: str,
    *,
    body: CardMoveToProject,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/cards/{card_id}/move-to-project".format(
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
) -> CardsMovedResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = CardsMovedResponse.from_dict(response.json())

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
) -> Response[CardsMovedResponse | ErrorResponse]:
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
    body: CardMoveToProject,
) -> Response[CardsMovedResponse | ErrorResponse]:
    """Move a card, and the cards below it, to another project.

     They go to the end of that project's top level, with their text, tags, milestones and attached
    files. Each gets
    a new ID, and its history there starts now. The originals go to the trash of the project they came
    from, whose
    history still has them, so anyone who shares that project can still read them.

    Links between these cards and others keep working, in both directions. [[Links]] in the text only do
    so between
    cards that move together, as they can't lead to another project. Links to people and to
    conversations
    with the Assistant stay behind, and so does text read from an attached file, which can be read
    again.

    Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project
    has
    nowhere to keep it or several places and location_id doesn't say which, or when a script or a
    conversation with the Assistant is among the cards. Moving a card to the project it is in is an
    InvalidMove.

    Args:
        project_id (str):
        card_id (str):
        body (CardMoveToProject): The project a card moves to, and where that project keeps the
            files attached to it.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardsMovedResponse | ErrorResponse]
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
    body: CardMoveToProject,
) -> CardsMovedResponse | ErrorResponse | None:
    """Move a card, and the cards below it, to another project.

     They go to the end of that project's top level, with their text, tags, milestones and attached
    files. Each gets
    a new ID, and its history there starts now. The originals go to the trash of the project they came
    from, whose
    history still has them, so anyone who shares that project can still read them.

    Links between these cards and others keep working, in both directions. [[Links]] in the text only do
    so between
    cards that move together, as they can't lead to another project. Links to people and to
    conversations
    with the Assistant stay behind, and so does text read from an attached file, which can be read
    again.

    Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project
    has
    nowhere to keep it or several places and location_id doesn't say which, or when a script or a
    conversation with the Assistant is among the cards. Moving a card to the project it is in is an
    InvalidMove.

    Args:
        project_id (str):
        card_id (str):
        body (CardMoveToProject): The project a card moves to, and where that project keeps the
            files attached to it.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardsMovedResponse | ErrorResponse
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
    body: CardMoveToProject,
) -> Response[CardsMovedResponse | ErrorResponse]:
    """Move a card, and the cards below it, to another project.

     They go to the end of that project's top level, with their text, tags, milestones and attached
    files. Each gets
    a new ID, and its history there starts now. The originals go to the trash of the project they came
    from, whose
    history still has them, so anyone who shares that project can still read them.

    Links between these cards and others keep working, in both directions. [[Links]] in the text only do
    so between
    cards that move together, as they can't lead to another project. Links to people and to
    conversations
    with the Assistant stay behind, and so does text read from an attached file, which can be read
    again.

    Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project
    has
    nowhere to keep it or several places and location_id doesn't say which, or when a script or a
    conversation with the Assistant is among the cards. Moving a card to the project it is in is an
    InvalidMove.

    Args:
        project_id (str):
        card_id (str):
        body (CardMoveToProject): The project a card moves to, and where that project keeps the
            files attached to it.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[CardsMovedResponse | ErrorResponse]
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
    body: CardMoveToProject,
) -> CardsMovedResponse | ErrorResponse | None:
    """Move a card, and the cards below it, to another project.

     They go to the end of that project's top level, with their text, tags, milestones and attached
    files. Each gets
    a new ID, and its history there starts now. The originals go to the trash of the project they came
    from, whose
    history still has them, so anyone who shares that project can still read them.

    Links between these cards and others keep working, in both directions. [[Links]] in the text only do
    so between
    cards that move together, as they can't lead to another project. Links to people and to
    conversations
    with the Assistant stay behind, and so does text read from an attached file, which can be read
    again.

    Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project
    has
    nowhere to keep it or several places and location_id doesn't say which, or when a script or a
    conversation with the Assistant is among the cards. Moving a card to the project it is in is an
    InvalidMove.

    Args:
        project_id (str):
        card_id (str):
        body (CardMoveToProject): The project a card moves to, and where that project keeps the
            files attached to it.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        CardsMovedResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            card_id=card_id,
            client=client,
            body=body,
        )
    ).parsed
