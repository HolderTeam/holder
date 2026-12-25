from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.ai_provider_disconnect_response import AiProviderDisconnectResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    provider: str,
    account: str,
) -> dict[str, Any]:

    _kwargs: dict[str, Any] = {
        "method": "delete",
        "url": "/ai/providers/{provider}/accounts/{account}".format(
            provider=quote(str(provider), safe=""),
            account=quote(str(account), safe=""),
        ),
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> AiProviderDisconnectResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = AiProviderDisconnectResponse.from_dict(response.json())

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

    if response.status_code == 503:
        response_503 = ErrorResponse.from_dict(response.json())

        return response_503

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[AiProviderDisconnectResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    provider: str,
    account: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[AiProviderDisconnectResponse | ErrorResponse]:
    """Remove the connected account locally and report whether remote revocation was confirmed.

     Remove the connected account locally and report whether remote revocation was confirmed.

    Args:
        provider (str):
        account (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiProviderDisconnectResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        provider=provider,
        account=account,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    provider: str,
    account: str,
    *,
    client: AuthenticatedClient | Client,
) -> AiProviderDisconnectResponse | ErrorResponse | None:
    """Remove the connected account locally and report whether remote revocation was confirmed.

     Remove the connected account locally and report whether remote revocation was confirmed.

    Args:
        provider (str):
        account (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiProviderDisconnectResponse | ErrorResponse
    """

    return sync_detailed(
        provider=provider,
        account=account,
        client=client,
    ).parsed


async def asyncio_detailed(
    provider: str,
    account: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[AiProviderDisconnectResponse | ErrorResponse]:
    """Remove the connected account locally and report whether remote revocation was confirmed.

     Remove the connected account locally and report whether remote revocation was confirmed.

    Args:
        provider (str):
        account (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiProviderDisconnectResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        provider=provider,
        account=account,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    provider: str,
    account: str,
    *,
    client: AuthenticatedClient | Client,
) -> AiProviderDisconnectResponse | ErrorResponse | None:
    """Remove the connected account locally and report whether remote revocation was confirmed.

     Remove the connected account locally and report whether remote revocation was confirmed.

    Args:
        provider (str):
        account (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiProviderDisconnectResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            provider=provider,
            account=account,
            client=client,
        )
    ).parsed
