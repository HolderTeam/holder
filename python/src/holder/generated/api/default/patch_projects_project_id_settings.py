from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.project_settings_response import ProjectSettingsResponse
from ...models.project_settings_update import ProjectSettingsUpdate
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    *,
    body: ProjectSettingsUpdate | Unset = UNSET,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "patch",
        "url": "/projects/{project_id}/settings".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    if not isinstance(body, Unset):
        _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ProjectSettingsResponse | None:
    if response.status_code == 200:
        response_200 = ProjectSettingsResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | ProjectSettingsResponse]:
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
    body: ProjectSettingsUpdate | Unset = UNSET,
) -> Response[ErrorResponse | ProjectSettingsResponse]:
    """Change what a project's people chose for it.

     The choice is committed to the project's repository, so it reaches everyone who syncs it. An update
    that changes
    nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a
    Conflict.

    Args:
        project_id (str):
        body (ProjectSettingsUpdate | Unset): A change to a project's shared settings. Each field
            left out keeps its value.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectSettingsResponse]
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
    body: ProjectSettingsUpdate | Unset = UNSET,
) -> ErrorResponse | ProjectSettingsResponse | None:
    """Change what a project's people chose for it.

     The choice is committed to the project's repository, so it reaches everyone who syncs it. An update
    that changes
    nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a
    Conflict.

    Args:
        project_id (str):
        body (ProjectSettingsUpdate | Unset): A change to a project's shared settings. Each field
            left out keeps its value.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectSettingsResponse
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
    body: ProjectSettingsUpdate | Unset = UNSET,
) -> Response[ErrorResponse | ProjectSettingsResponse]:
    """Change what a project's people chose for it.

     The choice is committed to the project's repository, so it reaches everyone who syncs it. An update
    that changes
    nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a
    Conflict.

    Args:
        project_id (str):
        body (ProjectSettingsUpdate | Unset): A change to a project's shared settings. Each field
            left out keeps its value.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectSettingsResponse]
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
    body: ProjectSettingsUpdate | Unset = UNSET,
) -> ErrorResponse | ProjectSettingsResponse | None:
    """Change what a project's people chose for it.

     The choice is committed to the project's repository, so it reaches everyone who syncs it. An update
    that changes
    nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a
    Conflict.

    Args:
        project_id (str):
        body (ProjectSettingsUpdate | Unset): A change to a project's shared settings. Each field
            left out keeps its value.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectSettingsResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
