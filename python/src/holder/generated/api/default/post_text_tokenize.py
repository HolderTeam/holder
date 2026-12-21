from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.tokenization_response import TokenizationResponse
from ...models.tokenize_request import TokenizeRequest
from ...types import Response


def _get_kwargs(
    *,
    body: TokenizeRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/text/tokenize",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | TokenizationResponse | None:
    if response.status_code == 200:
        response_200 = TokenizationResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 413:
        response_413 = ErrorResponse.from_dict(response.json())

        return response_413

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | TokenizationResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: TokenizeRequest,
) -> Response[ErrorResponse | TokenizationResponse]:
    """Split text into tokens with a named scheme.

     The caller chooses the language. Null asks for processing without one; core never
    substitutes a device setting such as the primary language. index splits and normalises
    text as Holder's search index does, so its normalised tokens are the terms search
    matches. It does not depend on language and reports none. segments takes every token segment
    finds for the language, with its kind, and case-folds words and numbers. stems also reduces
    words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
    stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
    they used. Results carry a version, so stored ones can tell when they are stale.

    Args:
        body (TokenizeRequest): Text to split into tokens, and how.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TokenizationResponse]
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
    body: TokenizeRequest,
) -> ErrorResponse | TokenizationResponse | None:
    """Split text into tokens with a named scheme.

     The caller chooses the language. Null asks for processing without one; core never
    substitutes a device setting such as the primary language. index splits and normalises
    text as Holder's search index does, so its normalised tokens are the terms search
    matches. It does not depend on language and reports none. segments takes every token segment
    finds for the language, with its kind, and case-folds words and numbers. stems also reduces
    words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
    stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
    they used. Results carry a version, so stored ones can tell when they are stale.

    Args:
        body (TokenizeRequest): Text to split into tokens, and how.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TokenizationResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: TokenizeRequest,
) -> Response[ErrorResponse | TokenizationResponse]:
    """Split text into tokens with a named scheme.

     The caller chooses the language. Null asks for processing without one; core never
    substitutes a device setting such as the primary language. index splits and normalises
    text as Holder's search index does, so its normalised tokens are the terms search
    matches. It does not depend on language and reports none. segments takes every token segment
    finds for the language, with its kind, and case-folds words and numbers. stems also reduces
    words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
    stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
    they used. Results carry a version, so stored ones can tell when they are stale.

    Args:
        body (TokenizeRequest): Text to split into tokens, and how.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TokenizationResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: TokenizeRequest,
) -> ErrorResponse | TokenizationResponse | None:
    """Split text into tokens with a named scheme.

     The caller chooses the language. Null asks for processing without one; core never
    substitutes a device setting such as the primary language. index splits and normalises
    text as Holder's search index does, so its normalised tokens are the terms search
    matches. It does not depend on language and reports none. segments takes every token segment
    finds for the language, with its kind, and case-folds words and numbers. stems also reduces
    words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
    stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
    they used. Results carry a version, so stored ones can tell when they are stale.

    Args:
        body (TokenizeRequest): Text to split into tokens, and how.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TokenizationResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
