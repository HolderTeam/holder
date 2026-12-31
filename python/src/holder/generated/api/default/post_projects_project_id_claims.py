from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.claim_response import ClaimResponse
from ...models.error_response import ErrorResponse
from ...models.new_claim import NewClaim
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: NewClaim,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/claims".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ClaimResponse | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = ClaimResponse.from_dict(response.json())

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
) -> Response[ClaimResponse | ErrorResponse]:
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
    body: NewClaim,
) -> Response[ClaimResponse | ErrorResponse]:
    """Record a name, fact, relationship or correction with its own ID.

     Names must contain a non-whitespace character. Holder keeps the original spelling.
    References must be in this project. A correction cites the original without withdrawing it.
    Record independent accounts separately, even when they agree.
    Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
    Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
    These two properties require undated claims without corrects. Withdraw a mistaken one by ID.

    Args:
        project_id (str):
        body (NewClaim): An assertion to record. Holder supplies the project, ID and recording
            time.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClaimResponse | ErrorResponse]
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
    body: NewClaim,
) -> ClaimResponse | ErrorResponse | None:
    """Record a name, fact, relationship or correction with its own ID.

     Names must contain a non-whitespace character. Holder keeps the original spelling.
    References must be in this project. A correction cites the original without withdrawing it.
    Record independent accounts separately, even when they agree.
    Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
    Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
    These two properties require undated claims without corrects. Withdraw a mistaken one by ID.

    Args:
        project_id (str):
        body (NewClaim): An assertion to record. Holder supplies the project, ID and recording
            time.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClaimResponse | ErrorResponse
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
    body: NewClaim,
) -> Response[ClaimResponse | ErrorResponse]:
    """Record a name, fact, relationship or correction with its own ID.

     Names must contain a non-whitespace character. Holder keeps the original spelling.
    References must be in this project. A correction cites the original without withdrawing it.
    Record independent accounts separately, even when they agree.
    Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
    Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
    These two properties require undated claims without corrects. Withdraw a mistaken one by ID.

    Args:
        project_id (str):
        body (NewClaim): An assertion to record. Holder supplies the project, ID and recording
            time.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ClaimResponse | ErrorResponse]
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
    body: NewClaim,
) -> ClaimResponse | ErrorResponse | None:
    """Record a name, fact, relationship or correction with its own ID.

     Names must contain a non-whitespace character. Holder keeps the original spelling.
    References must be in this project. A correction cites the original without withdrawing it.
    Record independent accounts separately, even when they agree.
    Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
    Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
    These two properties require undated claims without corrects. Withdraw a mistaken one by ID.

    Args:
        project_id (str):
        body (NewClaim): An assertion to record. Holder supplies the project, ID and recording
            time.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ClaimResponse | ErrorResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
