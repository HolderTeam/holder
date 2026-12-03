from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.new_translation import NewTranslation
from ...models.translation_response import TranslationResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: NewTranslation,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/translations".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | TranslationResponse | None:
    if response.status_code == 201:
        response_201 = TranslationResponse.from_dict(response.json())

        return response_201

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
) -> Response[ErrorResponse | TranslationResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: NewTranslation,
) -> Response[ErrorResponse | TranslationResponse]:
    """Save supplied translated pages as a new project resource.

     The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
    A missing or foreign source is not found. Submitted page numbers must exactly match the source
    pages, in order, including pages with empty text. Each successful call creates a separate resource.

    Args:
        project_id (str):
        body (NewTranslation): The text and provenance to save as a new translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TranslationResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: NewTranslation,
) -> ErrorResponse | TranslationResponse | None:
    """Save supplied translated pages as a new project resource.

     The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
    A missing or foreign source is not found. Submitted page numbers must exactly match the source
    pages, in order, including pages with empty text. Each successful call creates a separate resource.

    Args:
        project_id (str):
        body (NewTranslation): The text and provenance to save as a new translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TranslationResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: NewTranslation,
) -> Response[ErrorResponse | TranslationResponse]:
    """Save supplied translated pages as a new project resource.

     The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
    A missing or foreign source is not found. Submitted page numbers must exactly match the source
    pages, in order, including pages with empty text. Each successful call creates a separate resource.

    Args:
        project_id (str):
        body (NewTranslation): The text and provenance to save as a new translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TranslationResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: NewTranslation,
) -> ErrorResponse | TranslationResponse | None:
    """Save supplied translated pages as a new project resource.

     The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
    A missing or foreign source is not found. Submitted page numbers must exactly match the source
    pages, in order, including pages with empty text. Each successful call creates a separate resource.

    Args:
        project_id (str):
        body (NewTranslation): The text and provenance to save as a new translation.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TranslationResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
