from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.my_commit_author_choice import MyCommitAuthorChoice
from ...models.my_commit_author_response import MyCommitAuthorResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: MyCommitAuthorChoice,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "put",
        "url": "/projects/{project_id}/my-commit-author".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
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
    body: MyCommitAuthorChoice,
) -> Response[ErrorResponse | MyCommitAuthorResponse]:
    """Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.

     This makes no shared attribution claim or access change. Existing choices on other devices stay
    local.

    A stale revision or changed preview is a conflict. Automatic may disclose a different
    name or address as accounts, remotes or Git configuration change.

    Args:
        project_id (str):
        body (MyCommitAuthorChoice): Confirm an exact preview or provide a custom pair. This never
            publishes an attribution claim.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MyCommitAuthorResponse]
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
    body: MyCommitAuthorChoice,
) -> ErrorResponse | MyCommitAuthorResponse | None:
    """Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.

     This makes no shared attribution claim or access change. Existing choices on other devices stay
    local.

    A stale revision or changed preview is a conflict. Automatic may disclose a different
    name or address as accounts, remotes or Git configuration change.

    Args:
        project_id (str):
        body (MyCommitAuthorChoice): Confirm an exact preview or provide a custom pair. This never
            publishes an attribution claim.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MyCommitAuthorResponse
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
    body: MyCommitAuthorChoice,
) -> Response[ErrorResponse | MyCommitAuthorResponse]:
    """Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.

     This makes no shared attribution claim or access change. Existing choices on other devices stay
    local.

    A stale revision or changed preview is a conflict. Automatic may disclose a different
    name or address as accounts, remotes or Git configuration change.

    Args:
        project_id (str):
        body (MyCommitAuthorChoice): Confirm an exact preview or provide a custom pair. This never
            publishes an attribution claim.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MyCommitAuthorResponse]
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
    body: MyCommitAuthorChoice,
) -> ErrorResponse | MyCommitAuthorResponse | None:
    """Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.

     This makes no shared attribution claim or access change. Existing choices on other devices stay
    local.

    A stale revision or changed preview is a conflict. Automatic may disclose a different
    name or address as accounts, remotes or Git configuration change.

    Args:
        project_id (str):
        body (MyCommitAuthorChoice): Confirm an exact preview or provide a custom pair. This never
            publishes an attribution claim.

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
            body=body,
        )
    ).parsed
