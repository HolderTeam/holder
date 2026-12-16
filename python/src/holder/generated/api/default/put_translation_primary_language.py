from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.primary_translation_language import PrimaryTranslationLanguage
from ...models.primary_translation_settings import PrimaryTranslationSettings
from ...types import Response


def _get_kwargs(
    *,
    body: PrimaryTranslationLanguage,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "put",
        "url": "/translation/primary-language",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | PrimaryTranslationSettings | None:
    if response.status_code == 200:
        response_200 = PrimaryTranslationSettings.from_dict(response.json())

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
) -> Response[ErrorResponse | PrimaryTranslationSettings]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: PrimaryTranslationLanguage,
) -> Response[ErrorResponse | PrimaryTranslationSettings]:
    """Set the daemon's Primary language to one of the supported_languages returned by GET.

     Set the daemon's Primary language to one of the supported_languages returned by GET.

    Args:
        body (PrimaryTranslationLanguage): The daemon's device-local target for automatic
            translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | PrimaryTranslationSettings]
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
    body: PrimaryTranslationLanguage,
) -> ErrorResponse | PrimaryTranslationSettings | None:
    """Set the daemon's Primary language to one of the supported_languages returned by GET.

     Set the daemon's Primary language to one of the supported_languages returned by GET.

    Args:
        body (PrimaryTranslationLanguage): The daemon's device-local target for automatic
            translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | PrimaryTranslationSettings
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: PrimaryTranslationLanguage,
) -> Response[ErrorResponse | PrimaryTranslationSettings]:
    """Set the daemon's Primary language to one of the supported_languages returned by GET.

     Set the daemon's Primary language to one of the supported_languages returned by GET.

    Args:
        body (PrimaryTranslationLanguage): The daemon's device-local target for automatic
            translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | PrimaryTranslationSettings]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: PrimaryTranslationLanguage,
) -> ErrorResponse | PrimaryTranslationSettings | None:
    """Set the daemon's Primary language to one of the supported_languages returned by GET.

     Set the daemon's Primary language to one of the supported_languages returned by GET.

    Args:
        body (PrimaryTranslationLanguage): The daemon's device-local target for automatic
            translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | PrimaryTranslationSettings
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
