from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.keyphrase_request import KeyphraseRequest
from ...models.keyphrases_response import KeyphrasesResponse
from ...types import Response


def _get_kwargs(
    *,
    body: KeyphraseRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/text/keyphrases",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | KeyphrasesResponse | None:
    if response.status_code == 200:
        response_200 = KeyphrasesResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | KeyphrasesResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: KeyphraseRequest,
) -> Response[ErrorResponse | KeyphrasesResponse]:
    """Find the phrases that best say what a text is about.

     Reads the text alone: nothing about other texts or a project. Candidates are runs of up
    to max_words words and numbers within a sentence, beginning and ending with a word that
    is not a stopword, so "bank of England" can be one. Each word is scored from the text
    itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
    how early, how often capitalised, how many sentences hold it and how varied its
    neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
    same key are one; a phrase that only occurs within a longer one, which occurs at least
    twice, gives way to it; one that shares at least 80% of its character trigrams with a
    better phrase, or occurs once and contains one, is left out.

    Args:
        body (KeyphraseRequest): Text to find keyphrases in, and how many.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | KeyphrasesResponse]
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
    body: KeyphraseRequest,
) -> ErrorResponse | KeyphrasesResponse | None:
    """Find the phrases that best say what a text is about.

     Reads the text alone: nothing about other texts or a project. Candidates are runs of up
    to max_words words and numbers within a sentence, beginning and ending with a word that
    is not a stopword, so "bank of England" can be one. Each word is scored from the text
    itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
    how early, how often capitalised, how many sentences hold it and how varied its
    neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
    same key are one; a phrase that only occurs within a longer one, which occurs at least
    twice, gives way to it; one that shares at least 80% of its character trigrams with a
    better phrase, or occurs once and contains one, is left out.

    Args:
        body (KeyphraseRequest): Text to find keyphrases in, and how many.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | KeyphrasesResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: KeyphraseRequest,
) -> Response[ErrorResponse | KeyphrasesResponse]:
    """Find the phrases that best say what a text is about.

     Reads the text alone: nothing about other texts or a project. Candidates are runs of up
    to max_words words and numbers within a sentence, beginning and ending with a word that
    is not a stopword, so "bank of England" can be one. Each word is scored from the text
    itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
    how early, how often capitalised, how many sentences hold it and how varied its
    neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
    same key are one; a phrase that only occurs within a longer one, which occurs at least
    twice, gives way to it; one that shares at least 80% of its character trigrams with a
    better phrase, or occurs once and contains one, is left out.

    Args:
        body (KeyphraseRequest): Text to find keyphrases in, and how many.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | KeyphrasesResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: KeyphraseRequest,
) -> ErrorResponse | KeyphrasesResponse | None:
    """Find the phrases that best say what a text is about.

     Reads the text alone: nothing about other texts or a project. Candidates are runs of up
    to max_words words and numbers within a sentence, beginning and ending with a word that
    is not a stopword, so "bank of England" can be one. Each word is scored from the text
    itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
    how early, how often capitalised, how many sentences hold it and how varied its
    neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
    same key are one; a phrase that only occurs within a longer one, which occurs at least
    twice, gives way to it; one that shares at least 80% of its character trigrams with a
    better phrase, or occurs once and contains one, is left out.

    Args:
        body (KeyphraseRequest): Text to find keyphrases in, and how many.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | KeyphrasesResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
