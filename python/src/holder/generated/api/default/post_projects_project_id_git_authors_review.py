from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.git_author_review import GitAuthorReview
from ...models.git_author_review_result_response import GitAuthorReviewResultResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: GitAuthorReview,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/git-authors/review".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | GitAuthorReviewResultResponse | None:
    if response.status_code == 200:
        response_200 = GitAuthorReviewResultResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | GitAuthorReviewResultResponse]:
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
    body: GitAuthorReview,
) -> Response[ErrorResponse | GitAuthorReviewResultResponse]:
    """Apply a confirmed contributor review after checking HEAD and each pair's live evidence.

     Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
    On conflict preview again. A correction can change the person or dates for the same pair.
    A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.

    Args:
        project_id (str):
        body (GitAuthorReview): One confirmed review. Apply all links, any new person and any
            withdrawal together.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitAuthorReviewResultResponse]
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
    body: GitAuthorReview,
) -> ErrorResponse | GitAuthorReviewResultResponse | None:
    """Apply a confirmed contributor review after checking HEAD and each pair's live evidence.

     Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
    On conflict preview again. A correction can change the person or dates for the same pair.
    A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.

    Args:
        project_id (str):
        body (GitAuthorReview): One confirmed review. Apply all links, any new person and any
            withdrawal together.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitAuthorReviewResultResponse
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
    body: GitAuthorReview,
) -> Response[ErrorResponse | GitAuthorReviewResultResponse]:
    """Apply a confirmed contributor review after checking HEAD and each pair's live evidence.

     Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
    On conflict preview again. A correction can change the person or dates for the same pair.
    A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.

    Args:
        project_id (str):
        body (GitAuthorReview): One confirmed review. Apply all links, any new person and any
            withdrawal together.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitAuthorReviewResultResponse]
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
    body: GitAuthorReview,
) -> ErrorResponse | GitAuthorReviewResultResponse | None:
    """Apply a confirmed contributor review after checking HEAD and each pair's live evidence.

     Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
    On conflict preview again. A correction can change the person or dates for the same pair.
    A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.

    Args:
        project_id (str):
        body (GitAuthorReview): One confirmed review. Apply all links, any new person and any
            withdrawal together.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitAuthorReviewResultResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
