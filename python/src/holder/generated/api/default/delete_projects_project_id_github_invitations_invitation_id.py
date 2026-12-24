from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.git_hub_cancellation_result_response import (
    GitHubCancellationResultResponse,
)
from ...types import UNSET, Response


def _get_kwargs(
    project_id: str,
    invitation_id: str,
    *,
    login: str,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["login"] = login

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "delete",
        "url": "/projects/{project_id}/github/invitations/{invitation_id}".format(
            project_id=quote(str(project_id), safe=""),
            invitation_id=quote(str(invitation_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | GitHubCancellationResultResponse | None:
    if response.status_code == 200:
        response_200 = GitHubCancellationResultResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 403:
        response_403 = ErrorResponse.from_dict(response.json())

        return response_403

    if response.status_code == 404:
        response_404 = ErrorResponse.from_dict(response.json())

        return response_404

    if response.status_code == 409:
        response_409 = ErrorResponse.from_dict(response.json())

        return response_409

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if response.status_code == 502:
        response_502 = ErrorResponse.from_dict(response.json())

        return response_502

    if response.status_code == 503:
        response_503 = ErrorResponse.from_dict(response.json())

        return response_503

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | GitHubCancellationResultResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    login: str,
) -> Response[ErrorResponse | GitHubCancellationResultResponse]:
    """Cancel an invitation

     Cancel an invitation

    Args:
        project_id (str):
        invitation_id (str):
        login (str): Who was invited, to tell whether they accepted it first.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubCancellationResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        invitation_id=invitation_id,
        login=login,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    login: str,
) -> ErrorResponse | GitHubCancellationResultResponse | None:
    """Cancel an invitation

     Cancel an invitation

    Args:
        project_id (str):
        invitation_id (str):
        login (str): Who was invited, to tell whether they accepted it first.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubCancellationResultResponse
    """

    return sync_detailed(
        project_id=project_id,
        invitation_id=invitation_id,
        client=client,
        login=login,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    login: str,
) -> Response[ErrorResponse | GitHubCancellationResultResponse]:
    """Cancel an invitation

     Cancel an invitation

    Args:
        project_id (str):
        invitation_id (str):
        login (str): Who was invited, to tell whether they accepted it first.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubCancellationResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        invitation_id=invitation_id,
        login=login,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    login: str,
) -> ErrorResponse | GitHubCancellationResultResponse | None:
    """Cancel an invitation

     Cancel an invitation

    Args:
        project_id (str):
        invitation_id (str):
        login (str): Who was invited, to tell whether they accepted it first.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubCancellationResultResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            invitation_id=invitation_id,
            client=client,
            login=login,
        )
    ).parsed
