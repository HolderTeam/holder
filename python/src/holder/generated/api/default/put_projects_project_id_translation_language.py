from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.primary_translation_settings_response import (
    PrimaryTranslationSettingsResponse,
)
from ...models.project_translation_language import ProjectTranslationLanguage
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: ProjectTranslationLanguage,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "put",
        "url": "/projects/{project_id}/translation-language".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | PrimaryTranslationSettingsResponse | None:
    if response.status_code == 200:
        response_200 = PrimaryTranslationSettingsResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | PrimaryTranslationSettingsResponse]:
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
    body: ProjectTranslationLanguage,
) -> Response[ErrorResponse | PrimaryTranslationSettingsResponse]:
    """Give a project its own Primary language on this device, or null to use the daemon's again.

     It must be one of the supported_languages. Nobody else in the project gets it.

    Args:
        project_id (str):
        body (ProjectTranslationLanguage): A project's own Primary language, kept on this device
            and never shared with the project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | PrimaryTranslationSettingsResponse]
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
    body: ProjectTranslationLanguage,
) -> ErrorResponse | PrimaryTranslationSettingsResponse | None:
    """Give a project its own Primary language on this device, or null to use the daemon's again.

     It must be one of the supported_languages. Nobody else in the project gets it.

    Args:
        project_id (str):
        body (ProjectTranslationLanguage): A project's own Primary language, kept on this device
            and never shared with the project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | PrimaryTranslationSettingsResponse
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
    body: ProjectTranslationLanguage,
) -> Response[ErrorResponse | PrimaryTranslationSettingsResponse]:
    """Give a project its own Primary language on this device, or null to use the daemon's again.

     It must be one of the supported_languages. Nobody else in the project gets it.

    Args:
        project_id (str):
        body (ProjectTranslationLanguage): A project's own Primary language, kept on this device
            and never shared with the project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | PrimaryTranslationSettingsResponse]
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
    body: ProjectTranslationLanguage,
) -> ErrorResponse | PrimaryTranslationSettingsResponse | None:
    """Give a project its own Primary language on this device, or null to use the daemon's again.

     It must be one of the supported_languages. Nobody else in the project gets it.

    Args:
        project_id (str):
        body (ProjectTranslationLanguage): A project's own Primary language, kept on this device
            and never shared with the project.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | PrimaryTranslationSettingsResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
