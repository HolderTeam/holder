from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.segment_request import SegmentRequest
from ...models.segmentation_response import SegmentationResponse
from ...types import Response


def _get_kwargs(
    *,
    body: SegmentRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/text/segment",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | SegmentationResponse | None:
    if response.status_code == 200:
        response_200 = SegmentationResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | SegmentationResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: SegmentRequest,
) -> Response[ErrorResponse | SegmentationResponse]:
    """Divide text into tokens and sentences.

     The caller chooses the language; null asks for division without one. A registered
    TextSegmenter does the work, so languages written without spaces are divided properly;
    without one, core divides by Unicode's character properties, and segmenter says which did
    it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
    one's kind.

    Args:
        body (SegmentRequest): Text to divide into tokens and sentences.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SegmentationResponse]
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
    body: SegmentRequest,
) -> ErrorResponse | SegmentationResponse | None:
    """Divide text into tokens and sentences.

     The caller chooses the language; null asks for division without one. A registered
    TextSegmenter does the work, so languages written without spaces are divided properly;
    without one, core divides by Unicode's character properties, and segmenter says which did
    it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
    one's kind.

    Args:
        body (SegmentRequest): Text to divide into tokens and sentences.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SegmentationResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: SegmentRequest,
) -> Response[ErrorResponse | SegmentationResponse]:
    """Divide text into tokens and sentences.

     The caller chooses the language; null asks for division without one. A registered
    TextSegmenter does the work, so languages written without spaces are divided properly;
    without one, core divides by Unicode's character properties, and segmenter says which did
    it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
    one's kind.

    Args:
        body (SegmentRequest): Text to divide into tokens and sentences.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | SegmentationResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: SegmentRequest,
) -> ErrorResponse | SegmentationResponse | None:
    """Divide text into tokens and sentences.

     The caller chooses the language; null asks for division without one. A registered
    TextSegmenter does the work, so languages written without spaces are divided properly;
    without one, core divides by Unicode's character properties, and segmenter says which did
    it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
    one's kind.

    Args:
        body (SegmentRequest): Text to divide into tokens and sentences.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | SegmentationResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
