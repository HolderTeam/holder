from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.ai_assignment_undo_request import AiAssignmentUndoRequest
from ...models.ai_assignment_undo_response import AiAssignmentUndoResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    assignment_id: str,
    *,
    body: AiAssignmentUndoRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/ai/assignments/{assignment_id}/undo".format(
            assignment_id=quote(str(assignment_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> AiAssignmentUndoResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = AiAssignmentUndoResponse.from_dict(response.json())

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
) -> Response[AiAssignmentUndoResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    assignment_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiAssignmentUndoRequest,
) -> Response[AiAssignmentUndoResponse | ErrorResponse]:
    """Preview or undo confirmed saves from a local Assistant assignment.

     Confirm the same selection and explicitly identify any creations to move to Trash.
    Recheck dependencies and later edits before writing new Git saves. Refresh a stale
    preview before trying again. No model, conversation or external MCP access is used.

    Args:
        assignment_id (str):
        body (AiAssignmentUndoRequest): Preview or confirm a selection from a local assignment. No
            card contents are accepted.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiAssignmentUndoResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        assignment_id=assignment_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    assignment_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiAssignmentUndoRequest,
) -> AiAssignmentUndoResponse | ErrorResponse | None:
    """Preview or undo confirmed saves from a local Assistant assignment.

     Confirm the same selection and explicitly identify any creations to move to Trash.
    Recheck dependencies and later edits before writing new Git saves. Refresh a stale
    preview before trying again. No model, conversation or external MCP access is used.

    Args:
        assignment_id (str):
        body (AiAssignmentUndoRequest): Preview or confirm a selection from a local assignment. No
            card contents are accepted.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiAssignmentUndoResponse | ErrorResponse
    """

    return sync_detailed(
        assignment_id=assignment_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    assignment_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiAssignmentUndoRequest,
) -> Response[AiAssignmentUndoResponse | ErrorResponse]:
    """Preview or undo confirmed saves from a local Assistant assignment.

     Confirm the same selection and explicitly identify any creations to move to Trash.
    Recheck dependencies and later edits before writing new Git saves. Refresh a stale
    preview before trying again. No model, conversation or external MCP access is used.

    Args:
        assignment_id (str):
        body (AiAssignmentUndoRequest): Preview or confirm a selection from a local assignment. No
            card contents are accepted.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiAssignmentUndoResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        assignment_id=assignment_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    assignment_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiAssignmentUndoRequest,
) -> AiAssignmentUndoResponse | ErrorResponse | None:
    """Preview or undo confirmed saves from a local Assistant assignment.

     Confirm the same selection and explicitly identify any creations to move to Trash.
    Recheck dependencies and later edits before writing new Git saves. Refresh a stale
    preview before trying again. No model, conversation or external MCP access is used.

    Args:
        assignment_id (str):
        body (AiAssignmentUndoRequest): Preview or confirm a selection from a local assignment. No
            card contents are accepted.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiAssignmentUndoResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            assignment_id=assignment_id,
            client=client,
            body=body,
        )
    ).parsed
