from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.get_projects_project_id_my_commit_author_preview import (
    GetProjectsProjectIdMyCommitAuthorPreview,
)
from ...models.my_commit_author_response import MyCommitAuthorResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    *,
    preview: GetProjectsProjectIdMyCommitAuthorPreview
    | Unset = GetProjectsProjectIdMyCommitAuthorPreview.CURRENT,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    json_preview: str | Unset = UNSET
    if not isinstance(preview, Unset):
        json_preview = preview.value

    params["preview"] = json_preview

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/my-commit-author".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | MyCommitAuthorResponse | None:
    if response.status_code == 200:
        response_200 = MyCommitAuthorResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | MyCommitAuthorResponse]:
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
    preview: GetProjectsProjectIdMyCommitAuthorPreview
    | Unset = GetProjectsProjectIdMyCommitAuthorPreview.CURRENT,
) -> Response[ErrorResponse | MyCommitAuthorResponse]:
    """Show the next save's public Git fields privately, without changing any settings.

     Preview a different policy before choosing it. A pseudonym preview proposes a random
    address if this checkout has none. A custom choice supplies both fields directly.

    Args:
        project_id (str):
        preview (GetProjectsProjectIdMyCommitAuthorPreview | Unset):  Default:
            GetProjectsProjectIdMyCommitAuthorPreview.CURRENT.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MyCommitAuthorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        preview=preview,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    preview: GetProjectsProjectIdMyCommitAuthorPreview
    | Unset = GetProjectsProjectIdMyCommitAuthorPreview.CURRENT,
) -> ErrorResponse | MyCommitAuthorResponse | None:
    """Show the next save's public Git fields privately, without changing any settings.

     Preview a different policy before choosing it. A pseudonym preview proposes a random
    address if this checkout has none. A custom choice supplies both fields directly.

    Args:
        project_id (str):
        preview (GetProjectsProjectIdMyCommitAuthorPreview | Unset):  Default:
            GetProjectsProjectIdMyCommitAuthorPreview.CURRENT.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MyCommitAuthorResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        preview=preview,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    preview: GetProjectsProjectIdMyCommitAuthorPreview
    | Unset = GetProjectsProjectIdMyCommitAuthorPreview.CURRENT,
) -> Response[ErrorResponse | MyCommitAuthorResponse]:
    """Show the next save's public Git fields privately, without changing any settings.

     Preview a different policy before choosing it. A pseudonym preview proposes a random
    address if this checkout has none. A custom choice supplies both fields directly.

    Args:
        project_id (str):
        preview (GetProjectsProjectIdMyCommitAuthorPreview | Unset):  Default:
            GetProjectsProjectIdMyCommitAuthorPreview.CURRENT.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MyCommitAuthorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        preview=preview,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    preview: GetProjectsProjectIdMyCommitAuthorPreview
    | Unset = GetProjectsProjectIdMyCommitAuthorPreview.CURRENT,
) -> ErrorResponse | MyCommitAuthorResponse | None:
    """Show the next save's public Git fields privately, without changing any settings.

     Preview a different policy before choosing it. A pseudonym preview proposes a random
    address if this checkout has none. A custom choice supplies both fields directly.

    Args:
        project_id (str):
        preview (GetProjectsProjectIdMyCommitAuthorPreview | Unset):  Default:
            GetProjectsProjectIdMyCommitAuthorPreview.CURRENT.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MyCommitAuthorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            preview=preview,
        )
    ).parsed
