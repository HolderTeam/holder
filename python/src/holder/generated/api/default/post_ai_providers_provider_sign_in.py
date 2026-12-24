from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.ai_provider_sign_in_response import AiProviderSignInResponse
from ...models.error_response import ErrorResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    provider: str,
    *,
    account: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    json_account: None | str | Unset
    if isinstance(account, Unset):
        json_account = UNSET
    else:
        json_account = account
    params["account"] = json_account

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/ai/providers/{provider}/sign-in".format(
            provider=quote(str(provider), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> AiProviderSignInResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = AiProviderSignInResponse.from_dict(response.json())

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
) -> Response[AiProviderSignInResponse | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    provider: str,
    *,
    client: AuthenticatedClient | Client,
    account: None | str | Unset = UNSET,
) -> Response[AiProviderSignInResponse | ErrorResponse]:
    """Start or resume a provider sign-in using the system browser.

     Start or resume a provider sign-in using the system browser.

    Args:
        provider (str):
        account (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiProviderSignInResponse | ErrorResponse]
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
    *,
    client: AuthenticatedClient | Client,
    account: None | str | Unset = UNSET,
) -> AiProviderSignInResponse | ErrorResponse | None:
    """Start or resume a provider sign-in using the system browser.

     Start or resume a provider sign-in using the system browser.

    Args:
        provider (str):
        account (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiProviderSignInResponse | ErrorResponse
    """

    return sync_detailed(
        provider=provider,
        client=client,
        account=account,
    ).parsed


async def asyncio_detailed(
    provider: str,
    *,
    client: AuthenticatedClient | Client,
    account: None | str | Unset = UNSET,
) -> Response[AiProviderSignInResponse | ErrorResponse]:
    """Start or resume a provider sign-in using the system browser.

     Start or resume a provider sign-in using the system browser.

    Args:
        provider (str):
        account (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiProviderSignInResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        provider=provider,
        account=account,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    provider: str,
    *,
    client: AuthenticatedClient | Client,
    account: None | str | Unset = UNSET,
) -> AiProviderSignInResponse | ErrorResponse | None:
    """Start or resume a provider sign-in using the system browser.

     Start or resume a provider sign-in using the system browser.

    Args:
        provider (str):
        account (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiProviderSignInResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            provider=provider,
            client=client,
            account=account,
        )
    ).parsed
