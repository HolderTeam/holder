from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.holder_message_read import HolderMessageRead
from ...models.holder_message_summary_response import HolderMessageSummaryResponse
from ...types import Response


def _get_kwargs(
    *,
    body: HolderMessageRead,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/messages/read",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | HolderMessageSummaryResponse | None:
    if response.status_code == 200:
        response_200 = HolderMessageSummaryResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | HolderMessageSummaryResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: HolderMessageRead,
) -> Response[ErrorResponse | HolderMessageSummaryResponse]:
    """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

     Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

    Args:
        body (HolderMessageRead): A message to read.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | HolderMessageSummaryResponse]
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
    body: HolderMessageRead,
) -> ErrorResponse | HolderMessageSummaryResponse | None:
    """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

     Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

    Args:
        body (HolderMessageRead): A message to read.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | HolderMessageSummaryResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: HolderMessageRead,
) -> Response[ErrorResponse | HolderMessageSummaryResponse]:
    """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

     Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

    Args:
        body (HolderMessageRead): A message to read.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | HolderMessageSummaryResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: HolderMessageRead,
) -> ErrorResponse | HolderMessageSummaryResponse | None:
    """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

     Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big,
    or has
    a format version or type this Holder doesn't know is InvalidArgument.

    Args:
        body (HolderMessageRead): A message to read.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | HolderMessageSummaryResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
