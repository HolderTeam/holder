from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.translation_reference_list_response import (
    TranslationReferenceListResponse,
)
from ...types import UNSET, Response


def _get_kwargs(
    project_id: str,
    *,
    extraction_id: str,
    target_language: str,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["extraction_id"] = extraction_id

    params["target_language"] = target_language

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/translations".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | TranslationReferenceListResponse | None:
    if response.status_code == 200:
        response_200 = TranslationReferenceListResponse.from_dict(response.json())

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

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | TranslationReferenceListResponse]:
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
    extraction_id: str,
    target_language: str,
) -> Response[ErrorResponse | TranslationReferenceListResponse]:
    """List saved translations for an extraction and target language.

     List translations of the current extraction revision first when it is available.
    Within each group, reviewed translations precede automatic translations, and
    newer saves come first. Each result remains readable without the PDF or its source history.

    Args:
        project_id (str):
        extraction_id (str):
        target_language (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TranslationReferenceListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        extraction_id=extraction_id,
        target_language=target_language,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    extraction_id: str,
    target_language: str,
) -> ErrorResponse | TranslationReferenceListResponse | None:
    """List saved translations for an extraction and target language.

     List translations of the current extraction revision first when it is available.
    Within each group, reviewed translations precede automatic translations, and
    newer saves come first. Each result remains readable without the PDF or its source history.

    Args:
        project_id (str):
        extraction_id (str):
        target_language (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TranslationReferenceListResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        extraction_id=extraction_id,
        target_language=target_language,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    extraction_id: str,
    target_language: str,
) -> Response[ErrorResponse | TranslationReferenceListResponse]:
    """List saved translations for an extraction and target language.

     List translations of the current extraction revision first when it is available.
    Within each group, reviewed translations precede automatic translations, and
    newer saves come first. Each result remains readable without the PDF or its source history.

    Args:
        project_id (str):
        extraction_id (str):
        target_language (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | TranslationReferenceListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        extraction_id=extraction_id,
        target_language=target_language,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    extraction_id: str,
    target_language: str,
) -> ErrorResponse | TranslationReferenceListResponse | None:
    """List saved translations for an extraction and target language.

     List translations of the current extraction revision first when it is available.
    Within each group, reviewed translations precede automatic translations, and
    newer saves come first. Each result remains readable without the PDF or its source history.

    Args:
        project_id (str):
        extraction_id (str):
        target_language (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | TranslationReferenceListResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            extraction_id=extraction_id,
            target_language=target_language,
        )
    ).parsed
