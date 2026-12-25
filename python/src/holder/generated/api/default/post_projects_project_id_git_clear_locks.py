from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.cleared_git_locks_response import ClearedGitLocksResponse
from ...models.error_response import ErrorResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
) -> dict[str, Any]:

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/git/clear-locks".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ClearedGitLocksResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = ClearedGitLocksResponse.from_dict(response.json())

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

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ClearedGitLocksResponse | ErrorResponse]:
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
) -> Response[ClearedGitLocksResponse | ErrorResponse]:
    """Remove the lock files Git left in a project's repository, for RepositoryLocked.

     Holder clears old leftovers itself, so call this only when the user asks for it: they know
    whether another program, such as a Git client, is still working on the project. Cards, history and
    settings stay as they are. A lock file that can't be removed is RepositoryLocked.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClearedGitLocksResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ClearedGitLocksResponse | ErrorResponse | None:
    """Remove the lock files Git left in a project's repository, for RepositoryLocked.

     Holder clears old leftovers itself, so call this only when the user asks for it: they know
    whether another program, such as a Git client, is still working on the project. Cards, history and
    settings stay as they are. A lock file that can't be removed is RepositoryLocked.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClearedGitLocksResponse | ErrorResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ClearedGitLocksResponse | ErrorResponse]:
    """Remove the lock files Git left in a project's repository, for RepositoryLocked.

     Holder clears old leftovers itself, so call this only when the user asks for it: they know
    whether another program, such as a Git client, is still working on the project. Cards, history and
    settings stay as they are. A lock file that can't be removed is RepositoryLocked.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClearedGitLocksResponse | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ClearedGitLocksResponse | ErrorResponse | None:
    """Remove the lock files Git left in a project's repository, for RepositoryLocked.

     Holder clears old leftovers itself, so call this only when the user asks for it: they know
    whether another program, such as a Git client, is still working on the project. Cards, history and
    settings stay as they are. A lock file that can't be removed is RepositoryLocked.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClearedGitLocksResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
        )
    ).parsed
