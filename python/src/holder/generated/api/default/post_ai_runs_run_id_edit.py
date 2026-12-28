from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.ai_card_decision_response import AiCardDecisionResponse
from ...models.ai_card_edit_decision import AiCardEditDecision
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    run_id: str,
    *,
    body: AiCardEditDecision,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/ai/runs/{run_id}/edit".format(
            run_id=quote(str(run_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> AiCardDecisionResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = AiCardDecisionResponse.from_dict(response.json())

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
) -> Response[AiCardDecisionResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    run_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiCardEditDecision,
) -> Response[AiCardDecisionResponse | ErrorResponse]:
    """Apply or undo an explicitly reviewed replacement body without calling a provider.

     Returns one outcome. A stale comparison requires reloading the card and a new decision.
    Repeat the exact reviewed fields for undo. Never available as an assistant or MCP tool.

    Args:
        run_id (str):
        body (AiCardEditDecision): A local review of a replacement body for the exact card shown
            to the assistant.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiCardDecisionResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        run_id=run_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    run_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiCardEditDecision,
) -> AiCardDecisionResponse | ErrorResponse | None:
    """Apply or undo an explicitly reviewed replacement body without calling a provider.

     Returns one outcome. A stale comparison requires reloading the card and a new decision.
    Repeat the exact reviewed fields for undo. Never available as an assistant or MCP tool.

    Args:
        run_id (str):
        body (AiCardEditDecision): A local review of a replacement body for the exact card shown
            to the assistant.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiCardDecisionResponse | ErrorResponse
    """

    return sync_detailed(
        run_id=run_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    run_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiCardEditDecision,
) -> Response[AiCardDecisionResponse | ErrorResponse]:
    """Apply or undo an explicitly reviewed replacement body without calling a provider.

     Returns one outcome. A stale comparison requires reloading the card and a new decision.
    Repeat the exact reviewed fields for undo. Never available as an assistant or MCP tool.

    Args:
        run_id (str):
        body (AiCardEditDecision): A local review of a replacement body for the exact card shown
            to the assistant.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiCardDecisionResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        run_id=run_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    run_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: AiCardEditDecision,
) -> AiCardDecisionResponse | ErrorResponse | None:
    """Apply or undo an explicitly reviewed replacement body without calling a provider.

     Returns one outcome. A stale comparison requires reloading the card and a new decision.
    Repeat the exact reviewed fields for undo. Never available as an assistant or MCP tool.

    Args:
        run_id (str):
        body (AiCardEditDecision): A local review of a replacement body for the exact card shown
            to the assistant.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiCardDecisionResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            run_id=run_id,
            client=client,
            body=body,
        )
    ).parsed
