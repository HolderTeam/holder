from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.git_hub_device_approval import GitHubDeviceApproval
from ...models.git_hub_device_approval_result_response import (
    GitHubDeviceApprovalResultResponse,
)
from ...types import Response


def _get_kwargs(
    project_id: str,
    issue_number: str,
    *,
    body: GitHubDeviceApproval,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/github/device-requests/{issue_number}/approve".format(
            project_id=quote(str(project_id), safe=""),
            issue_number=quote(str(issue_number), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | GitHubDeviceApprovalResultResponse | None:
    if response.status_code == 200:
        response_200 = GitHubDeviceApprovalResultResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | GitHubDeviceApprovalResultResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    issue_number: str,
    *,
    client: AuthenticatedClient | Client,
    body: GitHubDeviceApproval,
) -> Response[ErrorResponse | GitHubDeviceApprovalResultResponse]:
    """Add a device to a project's repository, as its owner was shown it

     Checks the request with GitHub again, adds the device's key, records it in the project and closes
    the request.

    Args:
        project_id (str):
        issue_number (str):
        body (GitHubDeviceApproval): A request to approve, as the owner was shown it. It isn't
            added if it has changed since.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubDeviceApprovalResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        issue_number=issue_number,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    issue_number: str,
    *,
    client: AuthenticatedClient | Client,
    body: GitHubDeviceApproval,
) -> ErrorResponse | GitHubDeviceApprovalResultResponse | None:
    """Add a device to a project's repository, as its owner was shown it

     Checks the request with GitHub again, adds the device's key, records it in the project and closes
    the request.

    Args:
        project_id (str):
        issue_number (str):
        body (GitHubDeviceApproval): A request to approve, as the owner was shown it. It isn't
            added if it has changed since.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubDeviceApprovalResultResponse
    """

    return sync_detailed(
        project_id=project_id,
        issue_number=issue_number,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    issue_number: str,
    *,
    client: AuthenticatedClient | Client,
    body: GitHubDeviceApproval,
) -> Response[ErrorResponse | GitHubDeviceApprovalResultResponse]:
    """Add a device to a project's repository, as its owner was shown it

     Checks the request with GitHub again, adds the device's key, records it in the project and closes
    the request.

    Args:
        project_id (str):
        issue_number (str):
        body (GitHubDeviceApproval): A request to approve, as the owner was shown it. It isn't
            added if it has changed since.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubDeviceApprovalResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        issue_number=issue_number,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    issue_number: str,
    *,
    client: AuthenticatedClient | Client,
    body: GitHubDeviceApproval,
) -> ErrorResponse | GitHubDeviceApprovalResultResponse | None:
    """Add a device to a project's repository, as its owner was shown it

     Checks the request with GitHub again, adds the device's key, records it in the project and closes
    the request.

    Args:
        project_id (str):
        issue_number (str):
        body (GitHubDeviceApproval): A request to approve, as the owner was shown it. It isn't
            added if it has changed since.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubDeviceApprovalResultResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            issue_number=issue_number,
            client=client,
            body=body,
        )
    ).parsed
